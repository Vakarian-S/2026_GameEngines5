"""
Converts character models from GLB, the format Blender exports, to .vknmodel, the format the engine loads.

  python scripts/convert-models.py                  converts every GLB in models/ into assets/models/
  python scripts/convert-models.py --check          writes nothing, and exits 1 if a converted file is missing or old
  python scripts/convert-models.py --source A --target B      uses other folders

Each GLB becomes two files with its name: the .vknmodel, and the texture that was inside the GLB.
The script stops at a feature the engine does not support, and says which one.
It needs Python 3.10 or newer and no packages.

The .vknmodel layout, which tools/model-viewer.html reads too. Every number is little endian, and a text is UTF-8 filled up
with zero bytes:

  header     magic 'VKNM', version, submeshes, joints, vertices, indices, clips (4 bytes + 6 x u32)
             texture file name                                                (64 bytes)
  submeshes  name 32 bytes, linear colour 3 x f32, has a texture u32, uses the team colour u32, roughness f32,
             metallic f32, linear emissive colour 3 x f32, first index u32, index count u32
  joints     name 32 bytes, parent i32 (-1 for the root), rest rotation xyzw, rest translation xyz,
             inverse bind matrix 16 x f32 in columns
  vertices   position xyz, normal xyz, uv   (8 x f32)
  weights    4 x u8 joint, 4 x u8 weight. The four weights add up to 255
  indices    u32 each. Every submesh is one range of them
  clips      name 32 bytes, seconds f32, keys u32, then keys x joints x (rotation xyzw, translation xyz)
             The keys are evenly spaced, from 0 to the last second
"""
import argparse
import json
import struct
import sys
from pathlib import Path
from typing import NamedTuple

VERSION = 1
NAME_BYTES = 32
TEXTURE_NAME_BYTES = 64
# A key may sit this many seconds away from the even grid
KEY_TOLERANCE = 0.001

COMPONENTS = {5121: ("B", 1), 5123: ("H", 2), 5125: ("I", 4), 5126: ("f", 4)}
WIDTHS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
IMAGE_ENDINGS = {"image/jpeg": ".jpg", "image/png": ".png"}


class Unsupported(Exception):
    """The GLB is broken, or uses a feature the engine does not support."""


class Submesh(NamedTuple):
    """One material of a model, and the range of indices that uses it."""

    name: str
    color: tuple
    has_texture: bool
    uses_team_colour: bool
    roughness: float
    metallic: float
    emissive: tuple
    first: int
    count: int


def require(condition, problem):
    if not condition:
        raise Unsupported(problem)


def pack_name(name, size):
    data = name.encode("utf-8")
    require(len(data) < size, f"the name '{name}' is longer than {size - 1} bytes")
    return data.ljust(size, b"\0")


class Glb:
    """A GLB file, split into its JSON and its raw numbers."""

    def __init__(self, path):
        data = path.read_bytes()
        require(len(data) >= 20 and data[:4] == b"glTF", "this is not a GLB file")
        version, length, json_bytes, json_kind = struct.unpack_from("<4I", data, 4)
        require(version == 2, f"glTF version {version}, and only version 2 is supported")
        require(length == len(data), "the file is cut short")
        require(json_kind == 0x4E4F534A, "the first block is not JSON")
        self.json = json.loads(data[20:20 + json_bytes])
        self.numbers = data[20 + json_bytes + 8:]
        needed = self.json.get("extensionsRequired", [])
        require(not needed, f"it needs the extensions {', '.join(needed)}")

    def view(self, index):
        view = self.json["bufferViews"][index]
        require(view["buffer"] == 0, "its numbers are in another file")
        start = view.get("byteOffset", 0)
        return self.numbers[start:start + view["byteLength"]]

    def read(self, index, kinds):
        """Reads one list of numbers. kinds holds the number types the caller accepts"""
        accessor = self.json["accessors"][index]
        require("sparse" not in accessor and "bufferView" in accessor, "a sparse list of numbers")
        kind = accessor["componentType"]
        require(kind in kinds, f"a list with number type {kind}")
        code, size = COMPONENTS[kind]
        width = WIDTHS[accessor["type"]]
        data = self.view(accessor["bufferView"])
        stride = self.json["bufferViews"][accessor["bufferView"]].get("byteStride", width * size)
        start = accessor.get("byteOffset", 0)
        return [struct.unpack_from(f"<{width}{code}", data, start + i * stride) for i in range(accessor["count"])]


FLOATS = (5126,)
WHOLE_NUMBERS = (5121, 5123, 5125)


def read_skeleton(glb):
    """Returns the joints as (name, parent, rest rotation, rest translation, inverse bind) and each node's joint."""
    nodes = glb.json["nodes"]
    skins = glb.json.get("skins", [])
    require(skins, "it has no skeleton")
    joints = skins[0]["joints"]
    inverse_binds = glb.read(skins[0]["inverseBindMatrices"], FLOATS)
    for skin in skins[1:]:
        same = skin["joints"] == joints and glb.read(skin["inverseBindMatrices"], FLOATS) == inverse_binds
        require(same, "its meshes use different skeletons")
    require(len(joints) <= 256, f"{len(joints)} joints, and a vertex can only name 256")

    joint_of_node = {node: joint for joint, node in enumerate(joints)}
    parent_of_node = {child: node for node, data in enumerate(nodes) for child in data.get("children", [])}

    skeleton = []
    for joint, node in enumerate(joints):
        data = nodes[node]
        name = data.get("name", f"joint_{joint}")
        parent = joint_of_node.get(parent_of_node.get(node), -1)
        require(parent < joint, f"the joint '{name}' comes before its parent")
        require("matrix" not in data, f"the joint '{name}' stores a matrix")
        require(all(abs(axis - 1) < 1e-4 for axis in data.get("scale", (1, 1, 1))), f"the joint '{name}' has a scale")
        above = parent_of_node.get(node) if parent == -1 else None
        while above is not None:
            moved = {"matrix", "translation", "rotation", "scale"} & nodes[above].keys()
            require(not moved, f"the node above the joint '{name}' moves the skeleton. Apply its transform first")
            above = parent_of_node.get(above)
        skeleton.append((name, parent, tuple(data.get("rotation", (0, 0, 0, 1))),
                         tuple(data.get("translation", (0, 0, 0))), inverse_binds[joint]))
    return skeleton, joint_of_node


def pack_weights(weights):
    """Turns four float weights into four bytes that add up to 255. The biggest one takes the rounding error"""
    total = sum(weights)
    require(total > 0, "a vertex that no joint moves")
    packed = [round(weight * 255 / total) for weight in weights]
    packed[packed.index(max(packed))] += 255 - sum(packed)
    return tuple(packed)


def read_mesh(glb, joint_count):
    """Joins every mesh into one, stores equal vertices once, and gives each material one range of indices."""
    materials = glb.json.get("materials", [])
    vertices, weights, places = [], [], {}
    indices_of_material = [[] for _ in materials]
    for node in glb.json["nodes"]:
        if "mesh" not in node:
            continue
        name = node.get("name", "a mesh")
        require("skin" in node, f"'{name}' has no skeleton")
        for primitive in glb.json["meshes"][node["mesh"]]["primitives"]:
            require(primitive.get("mode", 4) == 4, f"'{name}' is not made of triangles")
            require("targets" not in primitive, f"'{name}' has morph targets")
            require("material" in primitive, f"'{name}' has no material")
            attributes = primitive["attributes"]
            for needed in ("POSITION", "NORMAL", "JOINTS_0", "WEIGHTS_0"):
                require(needed in attributes, f"'{name}' has no {needed}")
            require("JOINTS_1" not in attributes, f"'{name}' has vertices with more than 4 joints")
            has_texture = "baseColorTexture" in materials[primitive["material"]].get("pbrMetallicRoughness", {})
            require("TEXCOORD_0" in attributes or not has_texture, f"'{name}' has a texture and no UVs")

            positions = glb.read(attributes["POSITION"], FLOATS)
            normals = glb.read(attributes["NORMAL"], FLOATS)
            uvs = glb.read(attributes["TEXCOORD_0"], FLOATS) if "TEXCOORD_0" in attributes else [(0.0, 0.0)] * len(positions)
            joints = glb.read(attributes["JOINTS_0"], WHOLE_NUMBERS)
            float_weights = glb.read(attributes["WEIGHTS_0"], FLOATS)
            order = [i for i, in glb.read(primitive["indices"], WHOLE_NUMBERS)] if "indices" in primitive else range(len(positions))
            require(len(order) % 3 == 0, f"'{name}' ends in the middle of a triangle")
            for vertex in order:
                moved_by = joints[vertex]
                require(max(moved_by) < joint_count, f"'{name}' uses a joint that does not exist")
                key = (positions[vertex] + normals[vertex] + uvs[vertex], moved_by + pack_weights(float_weights[vertex]))
                if key not in places:
                    places[key] = len(vertices)
                    vertices.append(key[0])
                    weights.append(key[1])
                indices_of_material[primitive["material"]].append(places[key])
    require(vertices, "it has no mesh")

    submeshes, indices = [], []
    for material, material_indices in zip(materials, indices_of_material):
        if not material_indices:
            continue
        name, surface = material.get("name", "material"), material.get("pbrMetallicRoughness", {})
        # These two textures would change the numbers below for each pixel
        require("metallicRoughnessTexture" not in surface, f"'{name}' has a texture for its roughness")
        require("emissiveTexture" not in material, f"'{name}' has a texture for its glow")
        require("extensions" not in material, f"'{name}' uses {', '.join(material.get('extensions', {}))}")
        # A GLB leaves out a value that equals its default, so each default here is the one from the glTF standard
        # In Blender, the material named "team" marks the triangles that take the team colour
        submeshes.append(Submesh(name, tuple(surface.get("baseColorFactor", (1, 1, 1, 1))[:3]), "baseColorTexture" in surface,
                                 name == "team",
                                 surface.get("roughnessFactor", 1), surface.get("metallicFactor", 1),
                                 tuple(material.get("emissiveFactor", (0, 0, 0))), len(indices), len(material_indices)))
        indices += material_indices
    return vertices, weights, indices, submeshes


def read_texture(glb, stem):
    """Returns the texture's file name and its bytes, unchanged. Both are empty when there is no texture."""
    used = {material["pbrMetallicRoughness"]["baseColorTexture"]["index"] for material in glb.json.get("materials", [])
            if "baseColorTexture" in material.get("pbrMetallicRoughness", {})}
    images = {glb.json["textures"][texture]["source"] for texture in used}
    require(len(images) <= 1, f"{len(images)} textures, and only 1 is supported")
    if not images:
        return "", b""
    image = glb.json["images"][images.pop()]
    require("bufferView" in image, "its texture is in another file")
    require(image["mimeType"] in IMAGE_ENDINGS, f"its texture is {image['mimeType']}")
    return stem + IMAGE_ENDINGS[image["mimeType"]], glb.view(image["bufferView"])


def read_clip(glb, clip, skeleton, joint_of_node):
    """Returns the clip's name, its seconds and one pose per key. A joint with no curve keeps its rest pose."""
    name = clip.get("name", "clip")
    samplers = clip["samplers"]
    curves = [sampler.get("interpolation", "LINEAR") for sampler in samplers]
    require(set(curves) == {"LINEAR"}, f"the clip '{name}' has curves that are not linear")
    times = [time for time, in glb.read(samplers[0]["input"], FLOATS)]
    for sampler in samplers[1:]:
        same = [time for time, in glb.read(sampler["input"], FLOATS)] == times
        require(same, f"the joints of the clip '{name}' have their keys at different times")
    require(len(times) >= 2 and times[-1] > 0, f"the clip '{name}' has fewer than 2 keys")
    gap = times[-1] / (len(times) - 1)
    is_even = all(abs(time - key * gap) <= KEY_TOLERANCE for key, time in enumerate(times))
    require(is_even, f"the clip '{name}' has unevenly spaced keys, or starts after 0. Bake it in Blender")

    poses = [[[rotation, translation] for _, _, rotation, translation, _ in skeleton] for _ in times]
    for channel in clip["channels"]:
        path = channel["target"]["path"]
        require(path in ("rotation", "translation"), f"the clip '{name}' changes {path}")
        node = channel["target"].get("node")
        require(node in joint_of_node, f"the clip '{name}' moves something that is not a joint")
        for pose, value in zip(poses, glb.read(samplers[channel["sampler"]]["output"], FLOATS), strict=True):
            pose[joint_of_node[node]][0 if path == "rotation" else 1] = value
    return name, times[-1], poses


def convert(source):
    """Returns the files one GLB becomes, as a map from file name to bytes, and one line about them."""
    glb = Glb(source)
    skeleton, joint_of_node = read_skeleton(glb)
    vertices, weights, indices, submeshes = read_mesh(glb, len(skeleton))
    texture_name, texture = read_texture(glb, source.stem)
    clips = [read_clip(glb, clip, skeleton, joint_of_node) for clip in glb.json.get("animations", [])]

    out = bytearray(b"VKNM")
    out += struct.pack("<6I", VERSION, len(submeshes), len(skeleton), len(vertices), len(indices), len(clips))
    out += pack_name(texture_name, TEXTURE_NAME_BYTES)
    for submesh in submeshes:
        out += pack_name(submesh.name, NAME_BYTES)
        out += struct.pack("<3f2I5f2I", *submesh.color, submesh.has_texture, submesh.uses_team_colour, submesh.roughness,
                           submesh.metallic, *submesh.emissive, submesh.first, submesh.count)
    for name, parent, rotation, translation, inverse_bind in skeleton:
        out += pack_name(name, NAME_BYTES) + struct.pack("<i23f", parent, *rotation, *translation, *inverse_bind)
    for vertex in vertices:
        out += struct.pack("<8f", *vertex)
    for entry in weights:
        out += struct.pack("<8B", *entry)
    out += struct.pack(f"<{len(indices)}I", *indices)
    for name, seconds, poses in clips:
        out += pack_name(name, NAME_BYTES) + struct.pack("<fI", seconds, len(poses))
        for pose in poses:
            for rotation, translation in pose:
                out += struct.pack("<7f", *rotation, *translation)

    files = {source.stem + ".vknmodel": bytes(out)}
    if texture:
        files[texture_name] = texture
    summary = (f"{len(submeshes)} submeshes, {len(skeleton)} joints, {len(vertices)} vertices, {len(indices) // 3} triangles, "
               f"{len(clips)} clips, {len(out) // 1000} KB")
    return files, summary


def main():
    root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description="Converts character models from GLB to .vknmodel.")
    parser.add_argument("--source", type=Path, default=root / "models", help="the folder with the GLB files")
    parser.add_argument("--target", type=Path, default=root / "assets" / "models", help="the folder for the results")
    parser.add_argument("--check", action="store_true", help="write nothing, and fail if a result is missing or old")
    arguments = parser.parse_args()

    sources = sorted(arguments.source.glob("*.glb"))
    if not sources:
        print(f"no GLB files in {arguments.source}", file=sys.stderr)
        return 1

    failures = 0
    for source in sources:
        try:
            files, summary = convert(source)
        except Unsupported as problem:
            print(f"{source.name}: cannot convert, {problem}", file=sys.stderr)
            failures += 1
            continue
        except (KeyError, IndexError, ValueError, TypeError, struct.error) as problem:
            print(f"{source.name}: cannot convert, the file is broken ({type(problem).__name__}: {problem})", file=sys.stderr)
            failures += 1
            continue
        if arguments.check:
            old = [name for name, data in files.items()
                   if not (arguments.target / name).is_file() or (arguments.target / name).read_bytes() != data]
            for name in old:
                print(f"{name} is missing or old. Run python scripts/convert-models.py", file=sys.stderr)
            failures += bool(old)
            if not old:
                print(f"{source.stem}: up to date")
            continue
        arguments.target.mkdir(parents=True, exist_ok=True)
        for name, data in files.items():
            (arguments.target / name).write_bytes(data)
        print(f"{source.stem}: {summary}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())

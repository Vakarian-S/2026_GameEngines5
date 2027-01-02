#include "vulkan/AssetStore.h"
#include "vulkan/ObjLoader.h"

#include <iostream>
#include <memory>
#include <cassert>
#include <stdexcept>
#include <string>
#include <cstddef>
#include <algorithm>
#include <cstring>
#include <utility>

#include "core/LoadVKNModel.h"
#include "Vector.h"
#include "core/Paths.h"
#include "utils/MemoryMonitor.h"

/* CreateModel hands the file's vertices to the GPU as they are, so the two structs must match */
static_assert(sizeof(VKNModelVertex) == sizeof(Vertex));
static_assert(offsetof(VKNModelVertex, position) == offsetof(Vertex, position));
static_assert(offsetof(VKNModelVertex, normal) == offsetof(Vertex, normal));
static_assert(offsetof(VKNModelVertex, uv) == offsetof(Vertex, uv));

namespace
{
    /* =============== Constants =============== */
    /** How much light a surface that is not metal reflects, seen straight on. The glTF standard uses 4% for all of them */
    constexpr float kNonMetalReflection = 0.04f;

    /**
     * Turns the roughness of a model file into the shininess that Blinn-Phong needs.
     * @param roughness from 0 for a mirror to 1 for fully matte
     * @return the shininess, at least 1
     */
    float ShininessFrom(const float roughness)
    {
        const float roughness4 = std::max(roughness * roughness * roughness * roughness, 0.0001f);
        return std::max(2.0f / roughness4 - 2.0f, 1.0f);
    }

    /**
     * A tight highlight is brighter than a wide one, because it holds the same light in less space.
     * @param shininess what ShininessFrom returned
     * @return the specular strength
     */
    float SpecularStrengthFrom(const float shininess)
    {
        return kNonMetalReflection * (shininess + 8.0f) / 8.0f;
    }
}

Mesh::Mesh(
    const GPUContext& gpuContext,
    const TemporaryCommandBuffers& temporaryCommandBuffers,
    const std::span<const Vertex> vertices,
    const std::span<const uint32_t> indices,
    std::span<const VKNModelVertexWeights> weights
) :
    vertexBuffer(
        gpuContext,
        temporaryCommandBuffers,
        vertices.data(),
        vertices.size_bytes(),
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
        VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
        (gpuContext.SupportsRayQuery() ? VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR : 0)),
    indexBuffer(
        gpuContext,
        temporaryCommandBuffers,
        indices.data(),
        indices.size_bytes(),
        gpuContext.SupportsRayQuery()
            ? VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
            VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
            VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR
            : VK_BUFFER_USAGE_INDEX_BUFFER_BIT),
    indexCount(static_cast<uint32_t>(indices.size())),
    vertexCount(static_cast<uint32_t>(vertices.size()))
{
    if (!weights.empty())
    {
        assert(weights.size() == vertices.size() && "Every vertex needs one entry of weights");
        weightBuffer = std::make_unique<Buffer>(
            gpuContext, temporaryCommandBuffers, weights.data(), weights.size_bytes(),
            VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT);
    }
    if (gpuContext.SupportsRayQuery())
    {
        blas = BuildBottomLevelAccelerationStructure(gpuContext, temporaryCommandBuffers, vertexBuffer,
                                                     static_cast<std::uint32_t>(vertices.size()),
                                                     indexBuffer, indexCount);
    }
}

Material::Material(const GPUContext& gpuContext, const TemporaryCommandBuffers& temporaryCommandBuffers,
                   const MaterialDescriptors& materialDescriptors, const Texture& albedo,
                   const MaterialUniform& values) :
    /* Written once and read every frame, so it goes into GPU-only memory through a staging buffer, like a mesh */
    uniformBuffer(gpuContext, temporaryCommandBuffers, &values, sizeof(MaterialUniform),
                  VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT),
    descriptorSet(materialDescriptors.AllocateSet(albedo, uniformBuffer))
{
}

AssetStore::AssetStore(const GPUContext& gpuContext_, const TemporaryCommandBuffers& temporaryCommandBuffers_,
                       const MaterialDescriptors& materialDescriptors_) :
    gpuContext(gpuContext_),
    temporaryCommandBuffers(temporaryCommandBuffers_),
    materialDescriptors(materialDescriptors_)
{
}

MeshHandle AssetStore::CreateCube()
{
    if (cubeCache.has_value()) return cubeCache.value();
    /*
    * Four vertices per face, so each face has its own UVs. UV (0, 0) is the image's top-left
    * pixel and V grows downwards, so on the four side faces V = 0 sits at the top, y = +0.5
    */
    constexpr Vertex cubeVertices[] = {
        /* -Z face. Seen from outside, +X is to the left */
        {
            .position = MATH::Vec3(-0.5f, -0.5f, -0.5f), .normal = MATH::Vec3(0.0f, 0.0f, -1.0f),
            .uv = MATH::Vec2(1.0f, 1.0f)
        },
        {
            .position = MATH::Vec3(0.5f, -0.5f, -0.5f), .normal = MATH::Vec3(0.0f, 0.0f, -1.0f),
            .uv = MATH::Vec2(0.0f, 1.0f)
        },
        {
            .position = MATH::Vec3(0.5f, 0.5f, -0.5f), .normal = MATH::Vec3(0.0f, 0.0f, -1.0f),
            .uv = MATH::Vec2(0.0f, 0.0f)
        },
        {
            .position = MATH::Vec3(-0.5f, 0.5f, -0.5f), .normal = MATH::Vec3(0.0f, 0.0f, -1.0f),
            .uv = MATH::Vec2(1.0f, 0.0f)
        },
        /* +Z face, the one facing the camera. Seen from outside, +X is to the right */
        {
            .position = MATH::Vec3(-0.5f, -0.5f, 0.5f), .normal = MATH::Vec3(0.0f, 0.0f, 1.0f),
            .uv = MATH::Vec2(0.0f, 1.0f)
        },
        {
            .position = MATH::Vec3(0.5f, -0.5f, 0.5f), .normal = MATH::Vec3(0.0f, 0.0f, 1.0f),
            .uv = MATH::Vec2(1.0f, 1.0f)
        },
        {
            .position = MATH::Vec3(0.5f, 0.5f, 0.5f), .normal = MATH::Vec3(0.0f, 0.0f, 1.0f),
            .uv = MATH::Vec2(1.0f, 0.0f)
        },
        {
            .position = MATH::Vec3(-0.5f, 0.5f, 0.5f), .normal = MATH::Vec3(0.0f, 0.0f, 1.0f),
            .uv = MATH::Vec2(0.0f, 0.0f)
        },
        /* +X face. Seen from outside, -Z is to the right */
        {
            .position = MATH::Vec3(0.5f, -0.5f, -0.5f), .normal = MATH::Vec3(1.0f, 0.0f, 0.0f),
            .uv = MATH::Vec2(1.0f, 1.0f)
        },
        {
            .position = MATH::Vec3(0.5f, -0.5f, 0.5f), .normal = MATH::Vec3(1.0f, 0.0f, 0.0f),
            .uv = MATH::Vec2(0.0f, 1.0f)
        },
        {
            .position = MATH::Vec3(0.5f, 0.5f, 0.5f), .normal = MATH::Vec3(1.0f, 0.0f, 0.0f),
            .uv = MATH::Vec2(0.0f, 0.0f)
        },
        {
            .position = MATH::Vec3(0.5f, 0.5f, -0.5f), .normal = MATH::Vec3(1.0f, 0.0f, 0.0f),
            .uv = MATH::Vec2(1.0f, 0.0f)
        },
        /* -X face. Seen from outside, +Z is to the right */
        {
            .position = MATH::Vec3(-0.5f, -0.5f, 0.5f), .normal = MATH::Vec3(-1.0f, 0.0f, 0.0f),
            .uv = MATH::Vec2(1.0f, 1.0f)
        },
        {
            .position = MATH::Vec3(-0.5f, -0.5f, -0.5f), .normal = MATH::Vec3(-1.0f, 0.0f, 0.0f),
            .uv = MATH::Vec2(0.0f, 1.0f)
        },
        {
            .position = MATH::Vec3(-0.5f, 0.5f, -0.5f), .normal = MATH::Vec3(-1.0f, 0.0f, 0.0f),
            .uv = MATH::Vec2(0.0f, 0.0f)
        },
        {
            .position = MATH::Vec3(-0.5f, 0.5f, 0.5f), .normal = MATH::Vec3(-1.0f, 0.0f, 0.0f),
            .uv = MATH::Vec2(1.0f, 0.0f)
        },
        /* -Y face, the bottom. Seen from below, +X is to the right and +Z is at the top */
        {
            .position = MATH::Vec3(-0.5f, -0.5f, 0.5f), .normal = MATH::Vec3(0.0f, -1.0f, 0.0f),
            .uv = MATH::Vec2(0.0f, 0.0f)
        },
        {
            .position = MATH::Vec3(0.5f, -0.5f, 0.5f), .normal = MATH::Vec3(0.0f, -1.0f, 0.0f),
            .uv = MATH::Vec2(1.0f, 0.0f)
        },
        {
            .position = MATH::Vec3(0.5f, -0.5f, -0.5f), .normal = MATH::Vec3(0.0f, -1.0f, 0.0f),
            .uv = MATH::Vec2(1.0f, 1.0f)
        },
        {
            .position = MATH::Vec3(-0.5f, -0.5f, -0.5f), .normal = MATH::Vec3(0.0f, -1.0f, 0.0f),
            .uv = MATH::Vec2(0.0f, 1.0f)
        },
        /* +Y face, the top. Seen from above, +X is to the right and -Z is at the top */
        {
            .position = MATH::Vec3(-0.5f, 0.5f, 0.5f), .normal = MATH::Vec3(0.0f, 1.0f, 0.0f),
            .uv = MATH::Vec2(0.0f, 1.0f)
        },
        {
            .position = MATH::Vec3(-0.5f, 0.5f, -0.5f), .normal = MATH::Vec3(0.0f, 1.0f, 0.0f),
            .uv = MATH::Vec2(0.0f, 0.0f)
        },
        {
            .position = MATH::Vec3(0.5f, 0.5f, -0.5f), .normal = MATH::Vec3(0.0f, 1.0f, 0.0f),
            .uv = MATH::Vec2(1.0f, 0.0f)
        },
        {
            .position = MATH::Vec3(0.5f, 0.5f, 0.5f), .normal = MATH::Vec3(0.0f, 1.0f, 0.0f),
            .uv = MATH::Vec2(1.0f, 1.0f)
        },
    };
    /* Each number is a position in cubeVertices. Every three make one triangle */
    constexpr uint32_t cubeIndices[] = {
        /* -Z face */
        0, 2, 1, 2, 0, 3,
        /* +Z face */
        4, 5, 6, 4, 6, 7,
        /* +X face */
        8, 10, 9, 10, 8, 11,
        /* -X face */
        12, 14, 13, 14, 12, 15,
        /* -Y face */
        16, 18, 17, 18, 16, 19,
        /* +Y face */
        20, 22, 21, 22, 20, 23,
    };
    /* The new mesh's handle is its position in the list, so read the size before adding it */
    const MeshHandle handle{static_cast<uint32_t>(meshList.size())};
    /* Both arrays are copied into GPU memory once, here. The frame loop only reads them */
    meshList.push_back(std::make_unique<Mesh>(gpuContext, temporaryCommandBuffers, cubeVertices, cubeIndices));
    cubeCache = handle;
    return handle;
}

MeshHandle AssetStore::CreateMesh(const std::string& path)
{
    if (const auto it = meshCache.find(path); it != meshCache.end()) return it->second;
    MEMMON_PAUSE_LOGGING();
    /* The CPU copy lives only until the GPU copy exists */
    const auto [vertices, indices] = LoadObjFile(path);
    const MeshHandle handle{static_cast<uint32_t>(meshList.size())};
    meshList.push_back(std::make_unique<Mesh>(gpuContext, temporaryCommandBuffers, vertices,
                                              indices));
    meshCache.emplace(path, handle);
    return handle;
}

ModelHandle AssetStore::CreateModel(const std::string& path)
{
    if (const auto it = modelCache.find(path); it != modelCache.end()) return it->second;
    MEMMON_PAUSE_LOGGING();

    /* Not const, because the animation moves out of it at the end */
    VKNModel model = LoadModelFile(PATHS::ReadFile(path), path);

    if (model.submeshes.empty() || model.submeshes.size() > kMaxSubmeshes)
        throw std::runtime_error(
            path + ": it has " + std::to_string(model.submeshes.size()) + " submeshes, and the engine draws 1 to " +
            std::to_string(kMaxSubmeshes));

    for (const VKNSubmesh& submesh : model.submeshes)
    {
        if (!submesh.hasTexture) throw std::runtime_error(path + ": the submesh '" + submesh.name + "' has no texture");
    }

    ModelAsset asset;
    /* =============== Mesh =============== */
    std::vector<Vertex> vertices(model.vertices.size());
    std::memcpy(vertices.data(), model.vertices.data(), vertices.size() * sizeof(Vertex));
    asset.meshHandle = {static_cast<uint32_t>(meshList.size())};
    meshList.push_back(std::make_unique<Mesh>(
        gpuContext,
        temporaryCommandBuffers,
        vertices,
        model.indices,
        model.weights));

    /* =============== Texture =============== */
    const std::string folder = path.substr(0, path.find_last_of("/\\") + 1);
    const TextureHandle texture = CreateTexture(folder + model.texture);

    /* =============== Materials =============== */
    for (const VKNSubmesh& submesh : model.submeshes)
    {
        const float shininess = ShininessFrom(submesh.roughness);
        const MaterialHandle material = CreateMaterial({
            .albedo = texture,
            .shininess = shininess,
            .specularStrength = SpecularStrengthFrom(shininess),
            /* White changes nothing, so the shader shows the pure team colour */
            .colour = submesh.usesTeamColour ? MATH::Vec3(1.0f, 1.0f, 1.0f) : submesh.colour
        });
        asset.submeshes[asset.submeshCount] = {
            .material = material, .firstIndex = submesh.firstIndex, .indexCount = submesh.indexCount,
            .usesTeamColour = submesh.usesTeamColour
        };
        ++asset.submeshCount;
    }
    /* =============== Animation =============== */
    asset.animation = std::make_shared<const VKNAnimation>(std::move(model.animation));
    const ModelHandle handle = modelLibrary.Add(std::move(asset));
    modelCache.emplace(path, handle);
    return handle;
}

const Mesh& AssetStore::GetMesh(const MeshHandle mesh) const
{
    assert(mesh.index < meshList.size());
    return *meshList[mesh.index];
}

const CubeMap* AssetStore::GetCubemap(const CubeMapHandle cubemap) const
{
    if (cubemap.index == UINT32_MAX) return nullptr;
    assert(cubemap.index < cubeMapList.size());
    return cubeMapList[cubemap.index].get();
}

std::uint32_t AssetStore::GetAnimationClip(const ModelHandle model, const std::string& clipName) const
{
    const ModelAsset& asset = modelLibrary.Get(model);
    const std::vector<VKNModelClip>& clips = asset.animation.get()->clips;
    for (std::size_t i = 0; i < clips.size(); ++i)
    {
        if (clips[i].name == clipName) return static_cast<std::uint32_t>(i);
    }
    throw std::runtime_error("cannot find clip \"" + clipName + "\" in model " + std::to_string(model.index));
}

TextureHandle AssetStore::CreateTexture(const std::string& path)
{
    if (const auto it = textureCache.find(path); it != textureCache.end()) return it->second;
    MEMMON_PAUSE_LOGGING();
    /* The new texture's handle is its position in the list, so read the size before adding it */
    const TextureHandle handle{static_cast<uint32_t>(textureList.size())};
    textureList.push_back(std::make_unique<Texture>(gpuContext, temporaryCommandBuffers, path));
    textureCache.emplace(path, handle);
    return handle;
}

MaterialHandle AssetStore::CreateMaterial(const MaterialDesc& desc)
{
    for (const auto& [materialDescription, materialHandle] : materialCache)
    {
        if (
            materialDescription.shininess == desc.shininess &&
            materialDescription.specularStrength == desc.specularStrength &&
            materialDescription.albedo.index == desc.albedo.index &&
            materialDescription.colour.x == desc.colour.x &&
            materialDescription.colour.y == desc.colour.y &&
            materialDescription.colour.z == desc.colour.z
        )
        {
            return materialHandle;
        }
    }

    /* The pool has room for a fixed number of sets. Saying so here gives the reason, where Vulkan would only fail */
    if (materialList.size() == kMaxMaterials)
    {
        throw std::runtime_error("cannot create a material: the store already holds " +
            std::to_string(kMaxMaterials) + " materials");
    }
    assert(desc.albedo.index < textureList.size());

    const MaterialUniform values{
        .color = MATH::Vec4(desc.colour, 1.0f),
        .shininess = desc.shininess,
        .specularStrength = desc.specularStrength
    };
    /* The new material's handle is its position in the list, so read the size before adding it */
    const MaterialHandle handle{static_cast<uint32_t>(materialList.size())};
    materialList.push_back(std::make_unique<Material>(gpuContext, temporaryCommandBuffers, materialDescriptors,
                                                      *textureList[desc.albedo.index], values));
    materialCache.emplace_back(desc, handle);
    return handle;
}

CubeMapHandle AssetStore::CreateCubemap(const std::string& folderPath)
{
    if (const auto it = cubeMapCache.find(folderPath); it != cubeMapCache.end()) return it->second;
    MEMMON_PAUSE_LOGGING();
    /* The new texture's handle is its position in the list, so read the size before adding it */
    const CubeMapHandle handle{static_cast<uint32_t>(cubeMapList.size())};
    cubeMapList.push_back(std::make_unique<CubeMap>(gpuContext, temporaryCommandBuffers, folderPath));
    cubeMapCache.emplace(folderPath, handle);
    return handle;
}

VkDescriptorSet AssetStore::GetMaterialSet(const MaterialHandle material) const
{
    assert(material.index < materialList.size());
    return materialList[material.index]->descriptorSet;
}

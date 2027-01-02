#pragma once

#include "core/Handles.h"
#include "core/Material.h"

#include <string>

class ModelLibrary;

/**
 * The contract that lets a scene load assets using a renderer's loader, in our case currently the Vulkan Loader
 */
class AssetLoader
{
public:
    virtual ~AssetLoader() = default;

    /**
     * Copies a unit cube into GPU memory.
     * @return the handle that names the cube in draw items
     */
    virtual MeshHandle CreateCube() = 0;

    /**
     * Reads an OBJ file and copies its mesh into GPU memory.
     * @param path the OBJ file, as a path next to the executable, such as "assets/meshes/Mario.obj"
     * @return the handle that names the mesh in draw items
     */
    virtual MeshHandle CreateMesh(const std::string& path) = 0;

    /**
     * Reads a .vknmodel file and copies its mesh into GPU memory.
     * @param path the .vknmodel file, as a path next to the executable, such as "assets/models/wolf_lizard_06_brute.vknmodel"
     * @return the handle that names the model in the model library
     */
    virtual ModelHandle CreateModel(const std::string& path) = 0;

    /** @return every model this loader made, with its mesh, its submeshes, and its animation */
    virtual const ModelLibrary& GetModelLibrary() const = 0;

    /**
     * Looks up an animation clip by model and name on the Model Library resource
     * @param model model handle to look into for the clip
     * @param clipName name of the animation clip to find
     * @return the index of the animation clip inside the models clip list
     */
    virtual uint32_t GetAnimationClip(const ModelHandle model, const std::string& clipName) const = 0;

    /**
     * Loads an image file into GPU memory.
     * @param path the image file, as a path next to the executable, such as "assets/textures/skull_texture.jpg"
     * @return the handle that names the texture in a MaterialDesc
     */
    virtual TextureHandle CreateTexture(const std::string& path) = 0;

    /**
     * Copies a material's surface values into GPU memory and allocates the set that points at them and at its texture.
     * @param desc the texture and the surface values. The texture must come from this store
     * @return the handle that names the material in draw items
     */
    virtual MaterialHandle CreateMaterial(const MaterialDesc& desc) = 0;

    /**
     * Loads a set of 6 images into GPU memory as a cube map
     * @param folderPath The folder containing the 6 images, as a path next to the executable, such as "assets\skyboxes\test"
     * @return the handle that names the cubemap
     */
    virtual CubeMapHandle CreateCubemap(const std::string& folderPath) = 0;
};

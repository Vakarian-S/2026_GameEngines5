#pragma once
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>
#include <optional>

#include "Buffer.h"
#include "GPUContext.h"
#include "Texture.h"
#include "CubeMap.h"
#include "MaterialDescriptors.h"
#include "Vertex.h"
#include "AccelerationStructure.h"
#include "core/Material.h"
#include "core/AssetLoader.h"
#include "core/LoadVKNModel.h"
#include "core/ModelLibrary.h"

class TemporaryCommandBuffers;

/** One mesh in GPU memory: its corners, the corner numbers that make its triangles, and how many numbers there are. */
struct Mesh
{
    /**
     * Copies both arrays into GPU memory.
     * @param gpuContext the device to build on. It must outlive this mesh
     * @param temporaryCommandBuffers runs the copies into GPU memory
     * @param vertices the corners of the mesh
     * @param indices the corner numbers. Every three make one triangle
     * @param weights the weights of the joints for a vertex
     */
    Mesh(const GPUContext& gpuContext, const TemporaryCommandBuffers& temporaryCommandBuffers,
         std::span<const Vertex> vertices, std::span<const uint32_t> indices,
         std::span<const VKNModelVertexWeights> weights = {});

    Buffer vertexBuffer;
    Buffer indexBuffer;
    uint32_t indexCount;
    uint32_t vertexCount;
    
    /** Which joints pull each corner. Stays null for a mesh that never bends */
    std::unique_ptr<Buffer> weightBuffer;

    /** Bottom Level Acceleration Structure for this mesh. Stays null when ray queries are off */
    std::unique_ptr<AccelerationStructure> blas;
};

/** One material in GPU memory: the buffer that holds its surface values, and the set that points at that buffer and at its texture. */
struct Material
{
    /**
     * Copies the surface values into GPU memory, then allocates the set that points at them.
     * @param gpuContext the device to build on. It must outlive this material
     * @param temporaryCommandBuffers runs the copy into GPU memory
     * @param materialDescriptors allocates the set
     * @param albedo the texture the set points at. It must outlive this material
     * @param values the surface values. They are copied once and never change
     */
    Material(const GPUContext& gpuContext, const TemporaryCommandBuffers& temporaryCommandBuffers,
             const MaterialDescriptors& materialDescriptors, const Texture& albedo, const MaterialUniform& values);

    /** Declared before descriptorSet, because the set points at it and so it must exist first. */
    Buffer uniformBuffer;
    /** The set FrameLoop binds as set 1. The pool frees it */
    VkDescriptorSet descriptorSet;
};

/**
 * Owns every mesh, texture and material the renderer can draw. A handle is a position in its list,
 * so many draw items can share one mesh or one material.
 */
class AssetStore : public AssetLoader
{
public:
    /**
    * @param gpuContext_ The device to build on. It must outlive this object
    * @param temporaryCommandBuffers_ Runs the copies into GPU memory. It must outlive this object
    * @param materialDescriptors_ Allocates one set per material. It must outlive this object
    */
    AssetStore(const GPUContext& gpuContext_, const TemporaryCommandBuffers& temporaryCommandBuffers_,
               const MaterialDescriptors& materialDescriptors_);

    /* Holds Vulkan handles that the destructor destroys, so no copies or moves */
    AssetStore(const AssetStore&) = delete;
    AssetStore& operator=(const AssetStore&) = delete;
    AssetStore(AssetStore&&) = delete;
    AssetStore& operator=(AssetStore&&) = delete;


    /**
     * Copies a unit cube into GPU memory.
     * @return the handle that names the cube in draw items
     */
    MeshHandle CreateCube() override;

    /**
    * Reads an OBJ file and copies its mesh into GPU memory.
    * @param path the OBJ file, as a path next to the executable, such as "assets/meshes/Mario.obj"
    * @return the handle that names the mesh in draw items
    */
    MeshHandle CreateMesh(const std::string& path) override;

    /**
     * Reads a .vknmodel file and copies its mesh into GPU memory.
     * @param path the .vknmodel file, as a path next to the executable, such as "assets/models/wolf_lizard_06_brute.vknmodel"
     * @return the handle that names the model in the model library
     */
    ModelHandle CreateModel(const std::string& path) override;

    /** @return every model this loader made, with its mesh, its parts, and its animation */
    const ModelLibrary& GetModelLibrary() const override { return modelLibrary; }

    /**
     * Looks up an animation clip by model and name on the Model Library resource
     * @param model model handle to look into for the clip
     * @param clipName name of the animation clip to find
     * @return the index of the animation clip inside the models clip list
     */
    uint32_t GetAnimationClip(const ModelHandle model, const std::string& clipName) const override;

    /**
    * Loads an image file into GPU memory.
    * @param path the image file, as a path next to the executable, such as "assets/textures/skull_texture.jpg"
    * @return the handle that names the texture in a MaterialDesc
    */
    TextureHandle CreateTexture(const std::string& path) override;

    /**
     * Copies a material's surface values into GPU memory and allocates the set that points at them and at its texture.
     * @param desc the texture and the surface values. The texture must come from this store
     * @return the handle that names the material in draw items
     */
    MaterialHandle CreateMaterial(const MaterialDesc& desc) override;


    /**
     * Loads a set of 6 images into GPU memory as a cube map
     * @param folderPath The folder containing the 6 images, as a path next to the executable, such as "assets\skyboxes\test"
     * @return the handle that names the cubemap
     */
    CubeMapHandle CreateCubemap(const std::string& folderPath) override;

    /**
     * @param material a handle this store returned
     * @return the set that points at that material, which FrameLoop binds as set 1
     */
    VkDescriptorSet GetMaterialSet(MaterialHandle material) const;

    /**
     * @param mesh a handle this store returned
     * @return reference to the mesh it names
     */
    const Mesh& GetMesh(MeshHandle mesh) const;

    /**
     * 
     * @param cubemap a handle this store returned
     * @return Pointer to the cubemap it indexes, or nullptr if there is no sky.
     */
    const CubeMap* GetCubemap(CubeMapHandle cubemap) const;

private:
    /** Where the device comes from. */
    const GPUContext& gpuContext;

    /** Runs the copies into GPU memory when a mesh, a texture or a material is created. */
    const TemporaryCommandBuffers& temporaryCommandBuffers;

    /** Allocates one set per material when a material is created. */
    const MaterialDescriptors& materialDescriptors;

    /** Every mesh, in creation order. A Mesh cannot move, because a Buffer cannot, so each one lives behind a pointer */
    std::vector<std::unique_ptr<Mesh>> meshList;

    /** Every texture, in creation order. A Texture cannot move, so each one lives behind a pointer */
    std::vector<std::unique_ptr<Texture>> textureList;

    /** Every material, in creation order. Declared after textureList, so C++ destroys the materials before the textures they point at */
    std::vector<std::unique_ptr<Material>> materialList;

    /** Every model. It holds handles into the lists above, and the animations */
    ModelLibrary modelLibrary;

    /** Every Cubemap, in creation order */
    std::vector<std::unique_ptr<CubeMap>> cubeMapList;

    /** Cache for the cube, we only have one so we store that handle */
    std::optional<MeshHandle> cubeCache;
    /** Cache for the mesh, we search by path */
    std::unordered_map<std::string, MeshHandle> meshCache;
    /** Cache for the models, we search by path */
    std::unordered_map<std::string, ModelHandle> modelCache;
    /** Cache for the texture, we search by path */
    std::unordered_map<std::string, TextureHandle> textureCache;
    /** Cache for the materials, we search by values */
    std::vector<std::pair<MaterialDesc, MaterialHandle>> materialCache;
    /** Cache for the cubeMaps, we search by folder path */
    std::unordered_map<std::string, CubeMapHandle> cubeMapCache;
};

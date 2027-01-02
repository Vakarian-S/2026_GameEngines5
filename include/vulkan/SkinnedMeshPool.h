#pragma once
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include "Buffer.h"
#include "GPUContext.h"

class AssetStore;
struct SkinningList;

/**
 * The vertex buffers that the compute shader writes skinned meshes into.
 * Each skin item gets one buffer for one frame. The pool makes a new buffer only when a frame has more
 * skin items of one mesh than any frame before it.
 */
class SkinnedMeshPool
{
public:
    /** @param gpuContext_ the device to build on. It must outlive this object */
    explicit SkinnedMeshPool(const GPUContext& gpuContext_);

    /**
    * Gives a buffer to every skin item in the list. Called once per frame, before the commands are recorded.
    * @param skinningList what to skin this frame
    * @param assetStore where the meshes named in the list live
    */
    void AssignBuffers(const SkinningList& skinningList, const AssetStore& assetStore);

    /**
     * Obtains the buffer of a given skin Item, based on the skinning list given this frame to @c AssignBuffers
     * @param skinItem a place in the SkinningList that @c AssignBuffers got
     * @return the buffer that holds that item's skinned vertices this frame
     */
    const Buffer& GetVertices(uint32_t skinItem) const;

private:
    /** Every buffer that fits one mesh, and how many of them this frame uses */
    struct MeshBuffers
    {
        std::vector<std::unique_ptr<Buffer>> buffers;
        std::size_t usedCount = 0;
    };

    /** Where the device comes from. */
    const GPUContext& gpuContext;
    /** The buffers of each mesh, by mesh handle index */
    std::unordered_map<uint32_t, MeshBuffers> meshes;
    /** The buffer each skin item got this frame. It points into meshes, which owns the buffers */
    std::vector<const Buffer*> skinItemBuffers;
};

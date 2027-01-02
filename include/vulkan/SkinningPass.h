#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <vector>
#include <vulkan/vulkan_core.h>

#include "Buffer.h"
#include "ComputePipeline.h"
#include "GPUContext.h"
#include "SkinnedMeshPool.h"

class AssetStore;
struct SkinningList;

/** The data pushed before each dispatch. Must match skin.comp push constant */
struct SkinPushConstant
{
    /** Vertices at their rest position */
    VkDeviceAddress restVertices;
    /** Weights for each vertex */
    VkDeviceAddress weights;
    /** Skin matrices for each joint  */
    VkDeviceAddress skinMatrices;
    /** The final skinned vertices */
    VkDeviceAddress skinnedVertices;
    /** How many vertices are in this mesh*/
    uint32_t vertexCount;
};

/* Four 8-byte addresses, a 4-byte count, and 4 bytes of padding */
static_assert(sizeof(SkinPushConstant) == 40);

/**
 * Skins every mesh in the SkinningList with a compute shader, before anything is drawn.
 * The mesh pass then reads the result as ordinary vertices.
 */
class SkinningPass
{
public:
    /** @param gpuContext_ the device to build on. It must outlive this object */
    explicit SkinningPass(const GPUContext& gpuContext_);

    /**
     * Fills this slot's matrix buffer and the list of dispatches. Call it after this slot's fence wait.
     * @param frameSlot which frame slot's matrix buffer to write
     * @param skinningList what to skin this frame
     * @param assetStore where the meshes named in the list live
     */
    void Fill(uint32_t frameSlot, const SkinningList& skinningList, const AssetStore& assetStore);

    /**
    * Records one dispatch per skin item, with a barrier before and after. The GPU runs them after the submit.
    * @param commandBuffer the command buffer being recorded
    */
    void Record(VkCommandBuffer commandBuffer) const;
    
    /**
     * Obtains the buffer of a given skin Item, based on the skinning list given this frame to @c Fill
     * @param skinItem a place in the SkinningList that @c Fill got
     * @return the buffer that holds that item's skinned vertices this frame
     */
    const Buffer& GetSkinnedVertices(const uint32_t skinItem) const { return skinnedMeshes.GetVertices(skinItem); }

private:
    /** Where the device comes from. */
    const GPUContext& gpuContext;
    /** The pipeline settings for the compute pipeline.  */
    ComputePipeline pipeline;
    /** Pool used to store the skinned meshes */
    SkinnedMeshPool skinnedMeshes;
    /** A frame's Matrix buffer, with one per frame in flight */
    std::array<std::unique_ptr<Buffer>, kMaxFramesInFlight> matrixBuffers;
    /** The push constant that will be dispatched to the shader, one per skin item*/
    std::vector<SkinPushConstant> dispatches;
};

#include "vulkan/SkinningPass.h"

#include <cassert>

#include "core/SkinningList.h"
#include "vulkan/AssetStore.h"
#include "vulkan/Barriers.h"

namespace
{
    /** How many vertices one group skins. It matches local_size_x in skin.comp */
    constexpr uint32_t kVerticesPerGroup = 64;
}

SkinningPass::SkinningPass(const GPUContext& gpuContext_) :
    gpuContext(gpuContext_),
    pipeline(gpuContext_, "shaders/skin.comp.spv", sizeof(SkinPushConstant)),
    skinnedMeshes(gpuContext_)
{
}

void SkinningPass::Fill(uint32_t frameSlot, const SkinningList& skinningList, const AssetStore& assetStore)
{
    dispatches.clear();
    skinnedMeshes.AssignBuffers(skinningList, assetStore);
    if (skinningList.items.empty()) return;

    /* =============== 1. Copy The Matrices =============== */
    /* The slot's fence has passed, so the GPU no longer reads this buffer and a bigger one may replace it */
    std::unique_ptr<Buffer>& matrixBuffer = matrixBuffers[frameSlot];
    const VkDeviceSize bytes = skinningList.skinMatrices.size() * sizeof(MATH::Matrix4);
    if (matrixBuffer == nullptr || matrixBuffer->GetSize() < bytes)
    {
        /* Grow the buffer twice to give us more than enough memory */
        matrixBuffer = std::make_unique<Buffer>(
            gpuContext, bytes * 2,
            VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }
    matrixBuffer->Write(skinningList.skinMatrices.data(), bytes);

    /* =============== 2. Collect The Addresses =============== */
    const VkDeviceAddress matrices = matrixBuffer->GetDeviceAddress();
    for (uint32_t i = 0; i < skinningList.items.size(); ++i)
    {
        const SkinningItem& item = skinningList.items[i];
        const Mesh& mesh = assetStore.GetMesh(item.mesh);
        assert(mesh.weightBuffer != nullptr && "This mesh has no weights, so it cannot be skinned");
        dispatches.push_back({
            .restVertices = mesh.vertexBuffer.GetDeviceAddress(),
            .weights = mesh.weightBuffer->GetDeviceAddress(),
            .skinMatrices = matrices + item.firstJoint * sizeof(MATH::Matrix4),
            .skinnedVertices = skinnedMeshes.GetVertices(i).GetDeviceAddress(),
            .vertexCount = mesh.vertexCount
        });
    }
}

void SkinningPass::Record(const VkCommandBuffer commandBuffer) const
{
    if (dispatches.empty()) return;
    /* The last frame may still draw from these buffers or write them, and both frame slots share them */
    RecordMemoryBarrier(commandBuffer, {
                            .srcStageMask = VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT |
                            VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                            .srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                            .dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                            .dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT
                        });
    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline.GetPipeline());
    for (const SkinPushConstant& dispatch : dispatches)
    {
        vkCmdPushConstants(commandBuffer, pipeline.GetLayout(), VK_SHADER_STAGE_COMPUTE_BIT, 0,
                           sizeof(SkinPushConstant), &dispatch);
        /* Rounded up, so the last few vertices get a group too. No barrier, because each skin item has its own buffer */
        vkCmdDispatch(commandBuffer, (dispatch.vertexCount + kVerticesPerGroup - 1) / kVerticesPerGroup, 1, 1);
    }

    /* The mesh pass reads the skinned vertices, so it waits until the shader has written them */
    RecordMemoryBarrier(commandBuffer, {
                            .srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                            .srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                            .dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT,
                            .dstAccessMask = VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT
                        });
}

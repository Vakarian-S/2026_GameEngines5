#include "vulkan/SkinnedMeshPool.h"

#include <cassert>

#include "core/SkinningList.h"
#include "vulkan/AssetStore.h"
#include "vulkan/Vertex.h"

SkinnedMeshPool::SkinnedMeshPool(const GPUContext& gpuContext_) : gpuContext(gpuContext_)
{
}

void SkinnedMeshPool::AssignBuffers(const SkinningList& skinningList, const AssetStore& assetStore)
{
    skinItemBuffers.clear();
    for (auto& [meshIndex, mesh] : meshes) mesh.usedCount = 0;

    for (const SkinningItem& item : skinningList.items)
    {
        MeshBuffers& mesh = meshes[item.mesh.index];
        if (mesh.usedCount == mesh.buffers.size())
        {
            /* The compute shader writes it through its address, and the mesh pass reads it as vertices */
            mesh.buffers.push_back(std::make_unique<Buffer>(
                gpuContext, assetStore.GetMesh(item.mesh).vertexCount * sizeof(Vertex),
                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT));
        }
        skinItemBuffers.push_back(mesh.buffers[mesh.usedCount].get());
        ++mesh.usedCount;
    }
}

const Buffer& SkinnedMeshPool::GetVertices(const uint32_t skinItem) const
{
    assert(skinItem < skinItemBuffers.size() && "AssignBuffers did not get this skin item");
    return *skinItemBuffers[skinItem];
}

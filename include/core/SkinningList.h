#pragma once
#include <cstdint>
#include <memory_resource>
#include <vector>

#include "Handles.h"
#include "Matrix.h"

/** One animated instance of a model to skin this frame: the mesh it uses, and where its skin matrices start */
struct SkinningItem
{
    MeshHandle mesh;
    /** Index of this item's first matrix in SkinningList::skinMatrices */
    std::uint32_t firstJoint = 0;
};

/** Everything to skin this frame */
struct SkinningList
{
    /** @param memory where both lists take their memory from */
    explicit SkinningList(std::pmr::memory_resource* memory) : items(memory), skinMatrices(memory)
    {
    }
    /** All the meshes to skin */
    std::pmr::vector<SkinningItem> items;
    /** All the transformation matrices for all the joints used for the skinning items\n\n
     * The first N entries are the N joints for the first skinning item, */
    std::pmr::vector<MATH::Matrix4> skinMatrices;
};

/**
 * Pointer to a skinning list
 * @remarks @c DOCS::Resource
 */
struct SkinningListTarget
{
    SkinningList* list = nullptr;
};
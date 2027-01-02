#pragma once
#include <cstdint>
#include <memory_resource>
#include <vector>

#include "Handles.h"
#include "Matrix.h"

/**O ne animated instance of a model to bend this frame, with the mesh it uses as reference and an index pointing to its bending info  */
struct SkinningItem
{
    MeshHandle mesh;
    /** Index of this item's first matrix in SkinningList::skinMatrices */
    std::uint32_t firstJoint = 0;
};

/** Everything to bend this frame */
struct SkinningList
{
    /** @param memory where both lists take their memory from */
    explicit SkinningList(std::pmr::memory_resource* memory) : items(memory), skinMatrices(memory)
    {
    }
    /** All the meshes to bend */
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
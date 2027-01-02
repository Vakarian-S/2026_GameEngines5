#pragma once
#include <vector>
#include <memory_resource>
#include <cstdint>

#include "Handles.h"
#include "Matrix.h"

/** Used to indicate this doesnt have a skin item (No skeletal animation on this mesh) */
inline constexpr std::uint32_t kNoSkinItem = UINT32_MAX;

/** One thing to draw: which mesh, which material on it, and where it sits in the world. */
struct DrawItem
{
    MeshHandle mesh;
    MaterialHandle material;
    MATH::Matrix4 transform;
    /** False leaves the item out of the top level acceleration structure, so it casts no shadow */
    bool castsShadow = true;
    /** Which entry of TeamColours the shader multiplies in. 0 is white and changes nothing */
    std::uint8_t teamColour = 0;
    /** Where the item starts in the mesh's indices */
    std::uint32_t firstIndex = 0;
    /** The amount of indices to draw for this item. 0 If its the whole mesh */
    std::uint32_t indexCount = 0;
    /** Which item of the SkinningList bends this mesh */
    std::uint32_t skinItem = kNoSkinItem;
};

/* Two 4-byte handles, 16 floats of matrix, two 1-byte fields padded to 4 bytes and three 4-byte numbers. The frame arena in Application is sized from this */
static_assert(sizeof(DrawItem) == 88);

/** Everything to draw this frame. The caller picks the memory, so a frame arena can stand behind it. */
using DrawList = std::pmr::vector<DrawItem>;

/**
 * Pointer to a draw list
 * @remarks @c DOCS::Resource
 */
struct DrawListTarget
{
    DrawList* list = nullptr;
};

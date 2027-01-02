#pragma once
#include <array>
#include <cstddef>
#include <memory>
#include <cstdint>

#include "Handles.h"

struct VKNAnimation;
constexpr std::size_t kMaxSubmeshes = 3;

/** A submesh: the range of a model's indices that uses one material */
struct Submesh
{
    MaterialHandle material;
    std::uint32_t firstIndex;
    std::uint32_t indexCount;
    /** True when the entity's team colour tints this submesh */
    bool usesTeamColour;
};

/** An asset for a model. It includes its mesh and its animations */
struct ModelAsset
{
    MeshHandle meshHandle{};
    std::array<Submesh, kMaxSubmeshes> submeshes{};
    std::uint32_t submeshCount = 0;
    std::shared_ptr<const VKNAnimation> animation;
};

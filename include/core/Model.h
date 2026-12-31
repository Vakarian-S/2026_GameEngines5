#pragma once
#include <array>
#include <cstddef>
#include <memory>
#include <cstdint>

#include "Handles.h"

struct VKNAnimation;
constexpr std::size_t kMaxModelParts = 3;

/** A single part of a vkn Model, for different textures */
struct ModelRenderablePart
{
    MaterialHandle material;
    std::uint32_t firstIndex;
    std::uint32_t indexCount;
    /** True when the entity's team colour tints this part */
    bool usesTeamColour;
};

/** An asset for a model. It includes its mesh and its animations */
struct ModelAsset
{
    MeshHandle meshHandle{};
    std::array<ModelRenderablePart, kMaxModelParts> parts{};
    std::uint32_t partCount = 0;
    std::shared_ptr<const VKNAnimation> animation;
};

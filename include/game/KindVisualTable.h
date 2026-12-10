#pragma once
#include <array>

#include "game/ReplicationComponents.h"
#include "core/Components.h"

/**
 * The Renderable component that has to be given to all entites of the given kind
 */
struct KindVisual
{
    /** The Renderable component that will be used when creating an entity of this kind */
    RenderableComponent renderable;
    /** Scale for the transform when this visual is rendered */
    float scale = 1.0f;
};

/**
 * @par Client Only
 * Table containing all types of entity kinds we replicate and their corresponding renderables
 * @remarks @c DOCS::Resource @c DOCS::Netcode
 */
struct KindVisualTable
{
    /** Table containing all the visuals, one per entity kind, this includes the renderer and the scale */
    std::array<KindVisual, static_cast<std::size_t>(ReplicatedKind::Count)> visuals;
};

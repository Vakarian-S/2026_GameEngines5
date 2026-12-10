#include "core/systems/DrawRenderablesSystem.h"

#include <cassert>

#include "core/Components.h"
#include "core/DrawList.h"
#include "core/TransformBlend.h"
#include "core/time/FixedStepAlpha.h"
#include "ecs/Archetype.h"
#include "ecs/SystemContext.h"

DrawRenderablesSystem::DrawRenderablesSystem(World& world) :
    System("DrawRenderables",
           COMPONENTS::MaskOf<TransformComponent, RenderableComponent, PreviousStepTransformComponent>(), 0),
    raw(world, COMPONENTS::MaskOf<TransformComponent, RenderableComponent>(),
        COMPONENTS::MaskOf<PreviousStepTransformComponent>()),
    renderInterpolated(world, COMPONENTS::MaskOf<TransformComponent, RenderableComponent, PreviousStepTransformComponent>())
{
}

void DrawRenderablesSystem::Run(const SystemContext& context)
{
    assert(
        context.Get<DrawListTarget>().list != nullptr && "DrawRenderables runs in Extract, which hands it a draw list");
    DrawList& drawList = *context.Get<DrawListTarget>().list;
    const float fixedStepAlpha = context.Get<FixedStepAlpha>().alpha;

    uint32_t total = 0;
    for (const Archetype* archetype : raw.Matches()) total += archetype->Count();
    for (const Archetype* archetype : renderInterpolated.Matches()) total += archetype->Count();

    /* Reserved once, so the list takes one block from the frame arena */
    drawList.reserve(drawList.size() + total);

    raw.ForEachChunk([&](const ChunkView chunk)
    {
        const TransformComponent* transforms = chunk.Column<TransformComponent>();
        const RenderableComponent* renderables = chunk.Column<RenderableComponent>();
        const uint32_t rows = chunk.Count();
        for (uint32_t row = 0; row < rows; ++row)
        {
            const MATH::Matrix4 modelMatrixTransform = ModelMatrix(transforms[row]);
            drawList.push_back({
                renderables[row].meshHandle, renderables[row].materialHandle, modelMatrixTransform,
                renderables[row].castsShadow
            });
        }
    });
    renderInterpolated.ForEachChunk([&](const ChunkView chunk)
    {
        const TransformComponent* transforms = chunk.Column<TransformComponent>();
        const RenderableComponent* renderables = chunk.Column<RenderableComponent>();
        const PreviousStepTransformComponent* previous = chunk.Column<PreviousStepTransformComponent>();
        const uint32_t rows = chunk.Count();
        for (uint32_t row = 0; row < rows; ++row)
        {
            const MATH::Matrix4 modelMatrixTransform =
                ModelMatrix(BlendTransforms(previous[row].transform, transforms[row], fixedStepAlpha));
            drawList.push_back({
                renderables[row].meshHandle, renderables[row].materialHandle, modelMatrixTransform,
                renderables[row].castsShadow
            });
        }
    });
}

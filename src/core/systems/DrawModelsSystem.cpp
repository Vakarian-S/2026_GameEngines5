#include "core/systems/DrawModelsSystem.h"

#include <cassert>

#include "core/Components.h"
#include "core/DrawList.h"
#include "core/ModelLibrary.h"
#include "core/TeamColours.h"
#include "core/TransformBlend.h"
#include "core/time/FixedStep.h"
#include "ecs/Archetype.h"
#include "ecs/SystemContext.h"

namespace
{
    /**
     * Adds one draw item per part.
     * @param drawList the list to add to
     * @param library where the model's mesh and parts are
     * @param renderable the entity's model, and how this entity draws it
     * @param modelMatrix where the entity sits in the world
     */
    void AddParts(DrawList& drawList, const ModelLibrary& library, const ModelRenderableComponent& renderable,
                  const MATH::Matrix4& modelMatrix)
    {
        assert(renderable.teamColour < kMaxTeamColours && "The team colour table has no such entry");
        const ModelAsset& model = library.Get(renderable.modelHandle);
        assert(model.partCount <= kMaxModelParts);
        for (std::uint32_t i = 0; i < model.partCount; ++i)
        {
            const ModelRenderablePart& part = model.parts[i];
            drawList.push_back({
                .mesh = model.meshHandle,
                .material = part.material,
                .transform = modelMatrix,
                /* The shadow structure holds the whole mesh, so one part casts for all of them */
                .castsShadow = renderable.castsShadow && i == 0,
                .teamColour = part.usesTeamColour ? renderable.teamColour : std::uint8_t{0},
                .firstIndex = part.firstIndex,
                .indexCount = part.indexCount
            });
        }
    }
}

DrawModelsSystem::DrawModelsSystem(World& world) :
    System("DrawModels",
           COMPONENTS::MaskOf<TransformComponent, ModelRenderableComponent, PreviousStepTransformComponent>(), 0),
    raw(world, COMPONENTS::MaskOf<TransformComponent, ModelRenderableComponent>(),
        COMPONENTS::MaskOf<PreviousStepTransformComponent>()),
    renderInterpolated(world,
                       COMPONENTS::MaskOf<TransformComponent, ModelRenderableComponent,
                                          PreviousStepTransformComponent>())
{
}

void DrawModelsSystem::Run(const SystemContext& context)
{
    assert(context.Get<DrawListTarget>().list != nullptr && "DrawModels runs in Extract, which hands it a draw list");
    DrawList& drawList = *context.Get<DrawListTarget>().list;
    assert(context.Get<ModelLibrarySource>().library != nullptr && "The scene inserts the model library in OnCreate");
    const ModelLibrary& library = *context.Get<ModelLibrarySource>().library;
    const float fixedStepAlpha = context.Get<FixedStepAlpha>().alpha;

    uint32_t total = 0;
    for (const Archetype* archetype : raw.Matches()) total += archetype->Count();
    for (const Archetype* archetype : renderInterpolated.Matches()) total += archetype->Count();
    /* Room for every part a model can have, so the list takes one block from the frame arena */
    drawList.reserve(drawList.size() + total * kMaxModelParts);

    raw.ForEachChunk([&](const ChunkView chunk)
    {
        const TransformComponent* transforms = chunk.Column<TransformComponent>();
        const ModelRenderableComponent* models = chunk.Column<ModelRenderableComponent>();
        const uint32_t rows = chunk.Count();
        for (uint32_t row = 0; row < rows; ++row)
        {
            AddParts(drawList, library, models[row], ModelMatrix(transforms[row]));
        }
    });
    renderInterpolated.ForEachChunk([&](const ChunkView chunk)
    {
        const TransformComponent* transforms = chunk.Column<TransformComponent>();
        const ModelRenderableComponent* models = chunk.Column<ModelRenderableComponent>();
        const PreviousStepTransformComponent* previous = chunk.Column<PreviousStepTransformComponent>();
        const uint32_t rows = chunk.Count();
        for (uint32_t row = 0; row < rows; ++row)
        {
            AddParts(drawList, library, models[row],
                     ModelMatrix(BlendTransforms(previous[row].transform, transforms[row], fixedStepAlpha)));
        }
    });
}

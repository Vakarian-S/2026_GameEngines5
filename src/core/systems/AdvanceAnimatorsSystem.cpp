#include "core/systems/AdvanceAnimatorsSystem.h"

#include <algorithm>
#include <cassert>
#include <cmath>

#include "core/Components.h"
#include "core/LoadVKNModel.h"
#include "core/ModelLibrary.h"
#include "ecs/DeltaTime.h"
#include "ecs/SystemContext.h"

AdvanceAnimatorsSystem::AdvanceAnimatorsSystem(World& world) :
    System("AdvanceAnimators", COMPONENTS::MaskOf<AnimatorComponent, ModelRenderableComponent>(),
           COMPONENTS::MaskOf<AnimatorComponent>()),
    entities(world, COMPONENTS::MaskOf<AnimatorComponent, ModelRenderableComponent>())
{
}

void AdvanceAnimatorsSystem::Run(const SystemContext& context)
{
    const float deltaTime = context.Get<DeltaTime>().seconds;
    assert(
        context.Get<ModelLibrarySource>().library != nullptr &&
        "No ModelLibrarySource resource found, make sure the scene its inserting the resource on creation");
    const ModelLibrary& library = *context.Get<ModelLibrarySource>().library;

    entities.ForEachChunk([&](ChunkView chunk)
    {
        AnimatorComponent* animators = chunk.Column<AnimatorComponent>();
        const ModelRenderableComponent* models = chunk.Column<ModelRenderableComponent>();
        const uint32_t rows = chunk.Count();
        for (uint32_t row = 0; row < rows; ++row)
        {
            AnimatorComponent& animator = animators[row];
            const std::vector<VKNModelClip>& clips = library.Get(models[row].modelHandle).animation->clips;
            assert(animator.clip < clips.size() && "This model has no such clip");
            const float moved = animator.progress + deltaTime / clips[animator.clip].seconds;
            animator.progress = animator.loops ? moved - std::floor(moved) : std::min(moved, 1.0f);
        }
    });
}

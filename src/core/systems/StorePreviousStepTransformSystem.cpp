#include "core/systems/StorePreviousStepTransformSystem.h"

#include "core/Components.h"

StorePreviousStepTransformSystem::StorePreviousStepTransformSystem(World& world) :
    System("StorePreviousStepTransform", COMPONENTS::MaskOf<TransformComponent>(),
           COMPONENTS::MaskOf<PreviousStepTransformComponent>()),
    entities(world, COMPONENTS::MaskOf<TransformComponent, PreviousStepTransformComponent>())
{
}

void StorePreviousStepTransformSystem::Run(const SystemContext& context)
{
    entities.ForEachChunk([](ChunkView chunk)
    {
        const TransformComponent* transforms = chunk.Column<TransformComponent>();
        PreviousStepTransformComponent* previousStepTransforms = chunk.Column<PreviousStepTransformComponent>();
        const uint32_t rows = chunk.Count();
        for (uint32_t row = 0; row < rows; ++row)
        {
            previousStepTransforms[row].transform = transforms[row];
        }
    });
}

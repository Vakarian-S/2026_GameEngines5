#include "game/systems/RotateCharactersSystem.h"

#include "core/Components.h"
#include "ecs/DeltaTime.h"
#include "ecs/SystemContext.h"
#include "game/Components.h"
#include "math/Interpolation.h"

#include <cmath>

namespace
{
    /* =============== Constants ===============*/
    constexpr float kDecayRate = 15.f;
}

RotateCharactersSystem::RotateCharactersSystem(World& world) :
    System("RotateCharacters", COMPONENTS::MaskOf<TransformComponent, FacingComponent>(),
           COMPONENTS::MaskOf<TransformComponent>()),
    entities(world, COMPONENTS::MaskOf<TransformComponent, FacingComponent>())
{
}

void RotateCharactersSystem::Run(const SystemContext& context)
{
    const float deltaTime = context.Get<DeltaTime>().seconds;
    entities.ForEachChunk([&](ChunkView chunk)
    {
        TransformComponent* transforms = chunk.Column<TransformComponent>();
        const FacingComponent* facingComponents = chunk.Column<FacingComponent>();
        const std::uint32_t rows = chunk.Count();
        for (std::uint32_t row = 0; row < rows; row++)
        {
            float degrees = atan2(facingComponents[row].targetDirection.x, facingComponents[row].targetDirection.z) *
                kRadiansToDegrees;
            MATH::Quaternion target = MATH::QMath::angleAxisRotation(degrees, MATH::Vec3(0.f, 1.f, 0.f));
            transforms[row].orientation = MATH::ExponentialDecay(
                transforms[row].orientation,
                target,
                kDecayRate,
                deltaTime);
        }
    });
}

#include "game/systems/FollowCameraSystem.h"

#include <optional>

#include "core/Camera.h"
#include "core/Components.h"
#include "core/time/FixedStep.h"
#include "ecs/DeltaTime.h"
#include "ecs/SystemContext.h"
#include "game/Components.h"
#include "math/Interpolation.h"

namespace
{
    /* =============== Constants =============== */
    /** Offset from the camera pointing to the player */
    constexpr MATH::Vec3 kCameraOffset = MATH::Vec3(0.f, 24.f, 17.f);
    /** Decay Rate for the exponential decay */
    constexpr float kDecayRate = 3.f;
}

FollowCameraSystem::FollowCameraSystem(World& world) :
    System("FollowCamera", COMPONENTS::MaskOf<TransformComponent, PreviousStepTransformComponent, LocalPlayerTag>(), 0),
    localPlayer(world, COMPONENTS::MaskOf<TransformComponent, PreviousStepTransformComponent, LocalPlayerTag>()),
    localClientPlayers(world, COMPONENTS::MaskOf<TransformComponent, LocalPlayerTag>(),
                       COMPONENTS::MaskOf<PreviousStepTransformComponent>())
{
}

void FollowCameraSystem::Run(const SystemContext& context)
{
    auto& cameraResource = context.Get<Camera>();
    const auto& fixedStepAlpha = context.Get<FixedStepAlpha>();
    const auto& deltaTime = context.Get<DeltaTime>().seconds;
    std::optional<MATH::Vec3> playerPosition;

    if (auto chunk = localPlayer.Any())
    {
        const auto& transform = chunk->Column<TransformComponent>()[0];
        const auto& previous = chunk->Column<PreviousStepTransformComponent>()[0];
        playerPosition = MATH::Lerp(previous.transform.position, transform.position, fixedStepAlpha.alpha);
    }
    if (auto chunk = localClientPlayers.Any())
    {
        playerPosition = chunk->Column<TransformComponent>()[0].position;
    }
    
    if (!playerPosition) return;
    if (!smoothedTarget) smoothedTarget = *playerPosition;
    else
    {
        smoothedTarget = MATH::ExponentialDecay(
            *smoothedTarget,
            *playerPosition,
            kDecayRate,
            deltaTime);
    }
    cameraResource.view = MATH::MMath::lookAt(*smoothedTarget + kCameraOffset, *smoothedTarget,
                                              MATH::Vec3(0.f, 1.f, 0.f));
}

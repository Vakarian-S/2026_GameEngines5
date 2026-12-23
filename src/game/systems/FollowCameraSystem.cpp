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
    /* ======== Constants ======== */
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
    auto& fixedStepAlpha = context.Get<FixedStepAlpha>();
    auto& deltaTime = context.Get<DeltaTime>().seconds;
    std::optional<MATH::Vec3> playerPosition;
    localPlayer.ForEachChunk([&fixedStepAlpha, &playerPosition](ChunkView chunk)
    {
        /* We assume we only have a local player */
        const TransformComponent& transform = chunk.Column<TransformComponent>()[0];
        const PreviousStepTransformComponent& previousStepTransform = chunk.Column<PreviousStepTransformComponent>()[0];
        playerPosition = MATH::Lerp(previousStepTransform.transform.position, transform.position,
                                    fixedStepAlpha.alpha);
    });
    localClientPlayers.ForEachChunk([&playerPosition](ChunkView chunk)
        {
            const TransformComponent& transform = chunk.Column<TransformComponent>()[0];
            playerPosition = transform.position;
        }
    );
    if (!playerPosition.has_value()) return;
    if (!smoothedTarget.has_value())
    {
        smoothedTarget = playerPosition.value();
    }
    else
    {
        smoothedTarget = MATH::ExponentialDecay(
            smoothedTarget.value(),
            playerPosition.value(),
            kDecayRate,
            deltaTime);
    }
    cameraResource.view = MATH::MMath::lookAt(smoothedTarget.value() + kCameraOffset, smoothedTarget.value(),
                                              MATH::Vec3(0.f, 1.f, 0.f));
}

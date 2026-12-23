#include "game/systems/FollowCameraSystem.h"

#include "core/Camera.h"
#include "core/Components.h"
#include "core/time/FixedStep.h"
#include "ecs/SystemContext.h"
#include "game/Components.h"
#include "math/Interpolation.h"

namespace
{
    /* ======== Constants ======== */
    /** Offset from the camera pointing to the player */
    constexpr MATH::Vec3 kCameraOffset = MATH::Vec3(0.f, 24.f, 17.f);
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
    localPlayer.ForEachChunk([&cameraResource, &fixedStepAlpha](ChunkView chunk)
    {
        /* We assume we only have a local player */
        const TransformComponent& transform = chunk.Column<TransformComponent>()[0];
        const PreviousStepTransformComponent& previousStepTransform = chunk.Column<PreviousStepTransformComponent>()[0];
        const MATH::Vec3 targetPosition = MATH::Lerp(previousStepTransform.transform.position, transform.position,
                                                     fixedStepAlpha.alpha);
        cameraResource.view = MATH::MMath::lookAt(targetPosition + kCameraOffset, targetPosition,
                                                  MATH::Vec3(0.f, 1.f, 0.f));
    });
    localClientPlayers.ForEachChunk([&cameraResource](ChunkView chunk)
        {
            const TransformComponent& transform = chunk.Column<TransformComponent>()[0];
            cameraResource.view = MATH::MMath::lookAt(transform.position + kCameraOffset, transform.position,
                                                      MATH::Vec3(0.f, 1.f, 0.f));
        }
    );
}

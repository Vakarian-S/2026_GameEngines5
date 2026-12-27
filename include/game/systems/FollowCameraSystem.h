#pragma once
#include <optional>

#include "Vector.h"
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

/**
 * Makes the camera follow a player with the LocalPlayerTag
 */
class FollowCameraSystem : public System
{
public:
    /** @param world the world whose entities this system reads */
    explicit FollowCameraSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    /** Current Local Player for offline mode */
    Query localPlayer;
    /** Current local player for online clients */
    Query localClientPlayers;
    /** Contains the camera target position after an exponential decay.*/
    std::optional<MATH::Vec3> smoothedTarget = std::nullopt;
};

#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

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
};

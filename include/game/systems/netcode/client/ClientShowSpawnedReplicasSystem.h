#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

/**
 * @par Client Only
 * Checks all replicated entities that are pending to spawn into the world and adds their renderable components whenever
 * their scheduled spawn time occurs
 * @remarks @c DOCS::Netcode @c DOCS::SnapshotInterpolation
 */
class ClientShowSpawnedReplicasSystem : public System
{
public:
    /** @param world the world whose entities this system reads */
    explicit ClientShowSpawnedReplicasSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    /** All the replicated entities that are pending for spawn on the world */
    Query pendingEntities;
};



#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

/**
 * @par Client Only
 * Goes through all replicated entities and checks whether they are gone from the server messages and queues their
 * destruction once the corresponding gone tick arrives
 * @remarks @c DOCS::SnapshotInterpolation @c DOCS::Netcode
 */
class ClientDestroyGoneReplicasSystem : public System
{
public:
    /** @param world the world whose entities this system reads */
    explicit ClientDestroyGoneReplicasSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    /** Replicated entities to check for deletion */
    Query replicas;
};

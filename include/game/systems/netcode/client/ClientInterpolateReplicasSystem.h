#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

/**
 * @par Client Only
 * Writes each shown replica's transform from its server history at the interpolation clock's time,
 * and prints the [Replicas] stats line once a second
 * @remarks @c DOCS::Netcode @c DOCS::SnapshotInterpolation
 */
class ClientInterpolateReplicasSystem : public System
{
public:
    /** @param world the world whose replicas this system moves */
    explicit ClientInterpolateReplicasSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    /** Non-pending replicated entities that need updating based on interpolation */
    Query replicas;
    /** The newest server tick at the last frame. */
    std::uint32_t previousMaxServerTick = 0;
};

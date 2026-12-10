#pragma once
#include <cstdint>

#include "ecs/Query.h"
#include "ecs/System.h"
#include "net/NetMessages.h"

class World;

/**
 * @par Server Only
 * Last in Fixed. Each send tick, builds one snapshot of every ReplicatedComponent entity and sends
 * the same bytes to every authorized connection, unreliably
 * @remarks @c DOCS::Netcode
 */
class ServerSendSnapshotSystem : public System
{
public:
    /** @param world the world whose replicated entities and connections this system reads */
    explicit ServerSendSnapshotSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    /** Entities that go into each snapshot: a TransformComponent and a ReplicatedComponent */
    Query replicated;
    /** Connections that receive each snapshot: a ConnectionComponent and an AuthorizedConnectionTag */
    Query recipients;
    /** The snapshot being built, a member so its entries vector keeps its memory between ticks */
    NET::SnapshotNetMessage snapshot;
    /** Largest message GNS sends in one packet, read from the first connection. 0 until read */
    std::int32_t maxUnfragmentedBytes = 0;
    /** True once the "spans several packets" line has printed, so it prints once per run */
    bool warnedSpansPackets = false;
};
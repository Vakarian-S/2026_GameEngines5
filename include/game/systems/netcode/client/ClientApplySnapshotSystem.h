#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"
#include "game/ReplicationComponents.h"
#include "net/NetMessages.h"

#include <vector>

class World;

/**
 * @par Client Only
 * Reads inbox of snapshots sent by the server and applies the updates read to local entities
 * @attention Writes every snapshot of the frame, oldest first. New replicas start hidden, and gone ones are only marked
 * @remarks @c DOCS::Netcode @c DOCS::SnapshotInterpolation
 */
class ClientApplySnapshotSystem : public System
{
public:
    /** @param world the world whose entities this system reads */
    explicit ClientApplySnapshotSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    /** The Local entities that are tagged as components from the server */
    Query replicas;

    /** A replica first listed this frame, collected over all the frame's snapshots and created once after them */
    struct PendingReplica
    {
        /** The server entity this replica will mirror */
        NET::ServerEntity serverEntity;
        /** Which kind of entity it is. */
        ReplicatedKind kind;
        /** Server tick of the oldest snapshot of this frame that listed it */
        std::uint32_t firstServerTick;
        /** Server tick of the newest snapshot this frame that listed it */
        std::uint32_t lastSeenTick;
        /** Samples gathered from every snapshot of this frame that listed it */
        ServerTransformHistoryComponent history;
        /** Position from the first sample for the replica's starting transform */
        MATH::Vec3 position;
        /** Orientation from the first sample, for the replica's starting transform */
        MATH::Quaternion orientation;
    };

    /** This frame's snapshots, oldest first. A member so its memory is reused each frame */
    std::vector<const NET::SnapshotNetMessage*> ordered;
    /** This frame's new replicas, before they are created. A member so its memory is reused each frame */
    std::vector<PendingReplica> pending;
    /** A boolean to indicate if we received a snapshot with an unknown kind of entity */
    bool loggedUnknownKind = false;
};

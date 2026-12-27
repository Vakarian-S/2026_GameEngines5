#include "game/systems/netcode/client/ClientApplySnapshotSystem.h"

#include <iostream>

#include "core/Components.h"
#include "ecs/CommandBuffer.h"
#include "ecs/SystemContext.h"
#include "ecs/World.h"
#include "game/KindVisualTable.h"
#include "game/ReplicationComponents.h"
#include "game/ServerEntityMap.h"
#include "game/ServerTransformHistory.h"
#include "net/NetMessageInbox.h"
#include "net/NetMessages.h"
#include "net/SendRates.h"
#include "net/Tick.h"

#include <algorithm>

ClientApplySnapshotSystem::ClientApplySnapshotSystem(World& world) :
    System("ClientApplySnapshot", COMPONENTS::MaskOf<TransformComponent, ServerEntityComponent>(),
           COMPONENTS::MaskOf<ServerEntityComponent, ServerTransformHistoryComponent>()),
    replicas(world, COMPONENTS::MaskOf<TransformComponent, ServerEntityComponent>())
{
}

void ClientApplySnapshotSystem::Run(const SystemContext& context)
{
    ordered.clear();
    pending.clear();
    const auto& [snapshotInbox] = context.Get<NET::NetMessageInbox<NET::SnapshotNetMessage>>();
    if (snapshotInbox.empty()) return;

    auto& maxSnapshotTick = context.Get<NET::MaxSnapshotTick>();
    auto& serverEntityMap = context.Get<ServerEntityMap>();
    const auto& [visuals] = context.Get<KindVisualTable>();
    World& world = context.world;

    /* Order the snapshots in server time by their tick, oldest one first */
    for (const auto& entry : snapshotInbox)
    {
        ordered.emplace_back(&entry.message);
    }
    std::ranges::sort(ordered, [](const NET::SnapshotNetMessage* a, const NET::SnapshotNetMessage* b)
    {
        return NET::IsNewerTick(b->tick, a->tick);
    });

    /* Only a frame whose newest snapshot raised the max can prove a replica gone */
    const bool hasMaxTickRisen = NET::IsNewerTick(ordered.back()->tick, maxSnapshotTick.maxServerTick);
    if (hasMaxTickRisen) maxSnapshotTick.maxServerTick = ordered.back()->tick;

    /* =============== Write every snapshot into the histories, oldest first =============== */
    for (const NET::SnapshotNetMessage* snapshot : ordered)
    {
        /* Older than the history can hold, so its slots already belong to newer ticks */
        if (static_cast<std::int32_t>(maxSnapshotTick.maxServerTick - snapshot->tick) >=
            static_cast<std::int32_t>(kServerTransformHistorySlots * NET::kSnapshotIntervalTicks))
        {
            ++maxSnapshotTick.droppedOld;
            continue;
        }

        /* =============== Write every entity of the snapshot =============== */
        for (const NET::SnapshotEntry& entry : snapshot->entries)
        {
            if (entry.kind >= static_cast<std::uint8_t>(ReplicatedKind::Count))
            {
                if (!loggedUnknownKind)
                {
                    std::cout << "[Client] dropped a snapshot entry of unknown kind " << static_cast<int>(entry.kind) <<
                        "\n";
                    loggedUnknownKind = true;
                }
                continue;
            }

            const MATH::Vec3 position(entry.position[0], entry.position[1], entry.position[2]);
            const MATH::Quaternion orientation(entry.orientation[3],
                                               MATH::Vec3(entry.orientation[0], entry.orientation[1],
                                                          entry.orientation[2]));

            /*  Write the transform data on the corresponding Transform History Slot */
            if (const std::optional<Entity> replica = serverEntityMap.Find(world, entry.serverEntity))
            {
                WriteServerTransformHistorySample(*world.GetComponent<ServerTransformHistoryComponent>(*replica),
                                                  snapshot->tick, position, orientation);
                ServerEntityComponent* id = world.GetComponent<ServerEntityComponent>(*replica);
                /* A late snapshot fills its hole but never lowers lastSeenTick */
                if (NET::IsNewerTick(snapshot->tick, id->lastSeenTick)) id->lastSeenTick = snapshot->tick;
                continue;
            }

            /* Not in the map yet: collect it, because a reserved replica is invisible to Find */
            PendingReplica* found = nullptr;
            for (PendingReplica& candidate : pending)
            {
                if (candidate.serverEntity.index == entry.serverEntity.index &&
                    candidate.serverEntity.version == entry.serverEntity.version)
                {
                    found = &candidate;
                    break;
                }
            }
            if (!found)
            {
                found = &pending.emplace_back(PendingReplica{
                    .serverEntity = entry.serverEntity,
                    .kind = static_cast<ReplicatedKind>(entry.kind),
                    .firstServerTick = snapshot->tick,
                    .lastSeenTick = snapshot->tick,
                    .history = {},
                    .position = position,
                    .orientation = orientation
                });
            }
            WriteServerTransformHistorySample(found->history, snapshot->tick, position, orientation);
            found->lastSeenTick = snapshot->tick;
        }
    }

    /* =============== Create each new replica once, hidden until the interpolation tick reaches it =============== */
    for (const PendingReplica& replica : pending)
    {
        /* Not in the newest snapshot: it died within this frame, or a late snapshot listed one already gone */
        if (replica.lastSeenTick != maxSnapshotTick.maxServerTick) continue;

        const KindVisual& visual = visuals[static_cast<std::uint8_t>(replica.kind)];
        const Entity created = context.commands.CreateEntity(
            TransformComponent{
                .position = replica.position,
                .scale = MATH::Vec3(visual.scale, visual.scale, visual.scale),
                .orientation = replica.orientation
            },
            ServerEntityComponent{.serverEntity = replica.serverEntity, .lastSeenTick = replica.lastSeenTick},
            replica.history,
            PendingSpawnComponent{.firstServerTick = replica.firstServerTick, .kind = replica.kind}
        );
        serverEntityMap.Insert(replica.serverEntity, created);
    }

    /* =============== Mark each replica the newest snapshot did not list =============== */
    if (!hasMaxTickRisen) return;
    const std::uint32_t newestServerTick = maxSnapshotTick.maxServerTick;
    replicas.ForEachChunk([&serverEntityMap, newestServerTick](ChunkView chunk)
    {
        ServerEntityComponent* ids = chunk.Column<ServerEntityComponent>();
        const std::uint32_t rows = chunk.Count();
        for (std::uint32_t row = 0; row < rows; ++row)
        {
            if (ids[row].goneTick != 0 || ids[row].lastSeenTick == newestServerTick) continue;
            ids[row].goneTick = newestServerTick;
            /* Clears the slot only when its version matches, so a reused index keeps its new replica */
            serverEntityMap.Remove(ids[row].serverEntity);
        }
    });
}

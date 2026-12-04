#include "game/systems/ApplySnapshotSystem.h"

#include <iostream>

#include "core/Components.h"
#include "ecs/CommandBuffer.h"
#include "ecs/SystemContext.h"
#include "ecs/World.h"
#include "game/KindVisualTable.h"
#include "game/ReplicationComponents.h"
#include "game/ServerEntityMap.h"
#include "net/NetMessageInbox.h"
#include "net/NetMessages.h"
#include "net/Tick.h"

ApplySnapshotSystem::ApplySnapshotSystem(World& world) :
    System("ApplySnapshot", COMPONENTS::MaskOf<TransformComponent, ServerEntityComponent>(),
           COMPONENTS::MaskOf<TransformComponent, ServerEntityComponent>()),
    copies(world, COMPONENTS::MaskOf<TransformComponent, ServerEntityComponent>())
{
}

void ApplySnapshotSystem::Run(const SystemContext& context)
{
    const auto& [snapshotInbox] = context.Get<NET::NetMessageInbox<NET::SnapshotNetMessage>>();
    if (snapshotInbox.empty()) return;

    /* Picked by tick, not by arrival, because unreliable messages can arrive out of order */
    const NET::SnapshotNetMessage* newest = &snapshotInbox.front().message;
    for (const auto& entry : snapshotInbox)
    {
        if (NET::IsNewerTick(entry.message.tick, newest->tick)) newest = &entry.message;
    }
    auto& lastSnapshot = context.Get<NET::LastSnapshotTick>();
    if (!NET::IsNewerTick(newest->tick, lastSnapshot.lastAppliedTick))
    {
        ++lastSnapshot.droppedOld;
        return;
    }
    lastSnapshot.lastAppliedTick = newest->tick;
    /* Each snapshot is full state, so the newest holds everything the older ones in this frame do */
    const NET::SnapshotNetMessage& snapshot = *newest;
    auto& serverEntityMap = context.Get<ServerEntityMap>();
    const auto& [visuals] = context.Get<KindVisualTable>();
    World& world = context.world;   
    /* ========== Move or create a copy for each listed entity ========== */
    for (const NET::SnapshotEntry& entry : snapshot.entries)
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

        if (const std::optional<Entity> copy = serverEntityMap.Find(world, entry.serverEntity))
        {
            TransformComponent* transform = world.GetComponent<TransformComponent>(*copy);
            transform->position = position;
            transform->orientation = orientation;
            world.GetComponent<ServerEntityComponent>(*copy)->lastSeenTick = snapshot.tick;
            continue;
        }

        const KindVisual& visual = visuals[entry.kind];
        const Entity created = context.commands.CreateEntity(
            TransformComponent{
                .position = position,
                .scale = MATH::Vec3(visual.scale, visual.scale, visual.scale),
                .orientation = orientation
            },
            visual.renderable,
            ServerEntityComponent{.serverEntity = entry.serverEntity, .lastSeenTick = snapshot.tick}
        );
        serverEntityMap.Insert(entry.serverEntity, created);
    }

    /* ========== Destroy each copy this snapshot did not list ========== */
    copies.ForEachChunk([&context, &serverEntityMap, &snapshot](ChunkView chunk)
    {
        const Entity* entities = chunk.Entities();
        const ServerEntityComponent* ids = chunk.Column<ServerEntityComponent>();
        const std::uint32_t rows = chunk.Count();
        for (std::uint32_t row = 0; row < rows; ++row)
        {
            if (ids[row].lastSeenTick == snapshot.tick) continue;
            context.commands.DestroyEntity(entities[row]);
            /* Clears the slot only when its version matches, so a reused index keeps its new copy */
            serverEntityMap.Remove(ids[row].serverEntity);
        }
    });
}

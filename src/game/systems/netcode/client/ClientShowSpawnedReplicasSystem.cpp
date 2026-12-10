#include "game/systems/netcode/client/ClientShowSpawnedReplicasSystem.h"

#include "ecs/CommandBuffer.h"
#include "ecs/SystemContext.h"
#include "game/KindVisualTable.h"
#include "game/ReplicationComponents.h"
#include "net/SnapshotInterpolationClock.h"

ClientShowSpawnedReplicasSystem::ClientShowSpawnedReplicasSystem(World& world) :
    System("ClientShowSpawnedReplicas", COMPONENTS::MaskOf<PendingSpawnComponent>(), COMPONENTS::MaskOf<>()),
    pendingEntities(world, COMPONENTS::MaskOf<PendingSpawnComponent>())
{
}

void ClientShowSpawnedReplicasSystem::Run(const SystemContext& context)
{
    auto& clock = context.Get<NET::SnapshotInterpolationClock>();
    auto& commands = context.commands;
    const auto& [visuals] = context.Get<KindVisualTable>();
    if (!clock.started) return;
    pendingEntities.ForEachChunk([&clock, &commands, &visuals](ChunkView chunk)
    {
        const Entity* entities = chunk.Entities();
        PendingSpawnComponent* pendingSpawns = chunk.Column<PendingSpawnComponent>();
        const std::uint32_t rows = chunk.Count();
        for (std::uint32_t row = 0; row < rows; ++row)
        {
            if (!NET::IsNewerTick(pendingSpawns[row].firstServerTick, clock.interpolatedTick))
            {
                commands.AddComponent(entities[row],
                                      visuals[static_cast<std::uint8_t>(pendingSpawns[row].kind)].renderable);
                commands.RemoveComponent<PendingSpawnComponent>(entities[row]);
            }
        }
    });
}

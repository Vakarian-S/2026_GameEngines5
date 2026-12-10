#include "game/systems/netcode/client/ClientDestroyGoneReplicasSystem.h"

#include "ecs/CommandBuffer.h"
#include "ecs/SystemContext.h"
#include "game/ReplicationComponents.h"
#include "net/SnapshotInterpolationClock.h"

#include <cstdint>

ClientDestroyGoneReplicasSystem::ClientDestroyGoneReplicasSystem(World& world) :
    System("ClientDestroyGoneReplicas", COMPONENTS::MaskOf<ServerEntityComponent>(), COMPONENTS::MaskOf<>()),
    replicas(world, COMPONENTS::MaskOf<ServerEntityComponent>())
{
}

void ClientDestroyGoneReplicasSystem::Run(const SystemContext& context)
{
    auto& clock = context.Get<NET::SnapshotInterpolationClock>();
    if (!clock.started) return;
    auto& commands = context.commands;
    replicas.ForEachChunk([&clock, &commands](ChunkView chunk)
    {
        const ServerEntityComponent* serverEntityComponents = chunk.Column<ServerEntityComponent>();
        const std::uint32_t rows = chunk.Count();
        for (std::uint32_t row = 0; row < rows; ++row)
        {
            const std::uint32_t goneTick = serverEntityComponents[row].goneTick;
            if (goneTick != 0 && !NET::IsNewerTick(goneTick, clock.interpolatedTick))
            {
                commands.DestroyEntity(chunk.Entities()[row]);
            }
        }
    });
}

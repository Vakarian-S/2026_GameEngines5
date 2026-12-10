#include "game/systems/DestroyGoneReplicasSystem.h"

#include "ecs/CommandBuffer.h"
#include "ecs/SystemContext.h"
#include "game/ReplicationComponents.h"
#include "net/SnapshotInterpolationClock.h"

#include <cstdint>

DestroyGoneReplicasSystem::DestroyGoneReplicasSystem(World& world) :
    System("DestroyGoneReplicas", COMPONENTS::MaskOf<ServerEntityComponent>(), COMPONENTS::MaskOf<>()),
    replicas(world, COMPONENTS::MaskOf<ServerEntityComponent>())
{
}

void DestroyGoneReplicasSystem::Run(const SystemContext& context)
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

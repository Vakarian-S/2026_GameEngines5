#include "game/systems/netcode/client/ClientInterpolateReplicasSystem.h"

#include <cstdint>
#include <iomanip>
#include <iostream>
#include <utility>

#include "core/Components.h"
#include "ecs/DeltaTime.h"
#include "ecs/SystemContext.h"
#include "game/ClientReplicationStats.h"
#include "game/ReplicationComponents.h"
#include "game/ServerTransformHistory.h"
#include "net/SnapshotInterpolationClock.h"
#include "net/Tick.h"

ClientInterpolateReplicasSystem::ClientInterpolateReplicasSystem(World& world) :
    System("ClientInterpolateReplicas",
           COMPONENTS::MaskOf<TransformComponent, ServerTransformHistoryComponent, ServerEntityComponent>(),
           COMPONENTS::MaskOf<TransformComponent>()),
    replicas(world, COMPONENTS::MaskOf<TransformComponent, ServerTransformHistoryComponent, ServerEntityComponent>(),
             COMPONENTS::MaskOf<PendingSpawnComponent>())
{
}

void ClientInterpolateReplicasSystem::Run(const SystemContext& context)
{
    const auto& clock = context.Get<NET::SnapshotInterpolationClock>();
    if (!clock.started) return;
    const auto& maxSnapshotTick = context.Get<NET::MaxSnapshotTick>();
    auto& replicaStats = context.Get<ClientReplicationStats>();
    const bool blendOn = context.Get<NET::SnapshotInterpolationEnabled>().on;
    replicaStats.isSnapshotInterpolationEnabled = blendOn;

    /* What raw drawing would show this frame, counted in both modes. Skip the first frame, which has no previous */
    if (previousMaxServerTick != 0)
    {
        const auto newTicks = static_cast<std::int32_t>(maxSnapshotTick.maxServerTick - previousMaxServerTick);
        if (newTicks <= 0) ++replicaStats.rawFrozen;
        else if (std::cmp_greater(newTicks, NET::kSnapshotIntervalTicks)) ++replicaStats.rawSkipped;
    }
    previousMaxServerTick = maxSnapshotTick.maxServerTick;


    replicas.ForEachChunk([&clock, &replicaStats, blendOn](ChunkView chunk)
    {
        const ServerTransformHistoryComponent* histories = chunk.Column<ServerTransformHistoryComponent>();
        const ServerEntityComponent* ids = chunk.Column<ServerEntityComponent>();
        TransformComponent* transforms = chunk.Column<TransformComponent>();
        const std::uint32_t rows = chunk.Count();
        for (std::uint32_t row = 0; row < rows; ++row)
        {
            if (!blendOn)
            {
                const ServerTransformSample& newest =
                    histories[row].samples[ServerTransformHistorySlot(ids[row].lastSeenTick)];
                if (newest.serverTick == 0) continue;
                transforms[row].position = newest.position;
                transforms[row].orientation = newest.orientation;
                continue;
            }

            const bool gone = ids[row].goneTick != 0;
            const ServerTransformSampleResult result =
                ServerTransformHistorySample(histories[row], clock.interpolatedTick, clock.fraction, gone,
                                             transforms[row]);
            switch (result)
            {
            case ServerTransformSampleResult::Interpolated:
                ++replicaStats.interpolated;
                break;
            case ServerTransformSampleResult::Extrapolated:
                ++replicaStats.extrapolated;
                break;
            case ServerTransformSampleResult::Held:
                /* A gone replica holds while it waits for its goneTick, which is not starving */
                if (!gone) ++replicaStats.held;
                break;
            }
        }
    });
    /* =============== Stat Prints =============== */
    replicaStats.delaySum += static_cast<float>(
        static_cast<std::int32_t>(maxSnapshotTick.maxServerTick - clock.interpolatedTick)) - clock.fraction;
    ++replicaStats.frames;
    replicaStats.secondsSincePrint += context.Get<DeltaTime>().seconds;
    if (replicaStats.secondsSincePrint < 1.0f) return;

    std::cout << std::fixed << std::setprecision(1)
        << "[Replicas] Snapshot Interpolation: " << (replicaStats.isSnapshotInterpolationEnabled ? "on" : "off")
        << " | Interpolation delay " << replicaStats.delaySum / static_cast<float>(replicaStats.frames)
        << std::setprecision(2)
        << " | rate " << replicaStats.rateMin << ".." << replicaStats.rateMax
        << " | interpolated " << replicaStats.interpolated << " extrapolated " << replicaStats.extrapolated
        << " held " << replicaStats.held
        << " | resets " << replicaStats.resets
        << " | raw frozen " << replicaStats.rawFrozen << " skipped " << replicaStats.rawSkipped << "\n"
        << std::defaultfloat;
    replicaStats = ClientReplicationStats{};
}

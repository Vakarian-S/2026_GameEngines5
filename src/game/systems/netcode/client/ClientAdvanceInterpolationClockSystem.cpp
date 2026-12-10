#include "game/systems/netcode/client/ClientAdvanceInterpolationClockSystem.h"

#include <algorithm>

#include "core/time/FixedStep.h"
#include "ecs/DeltaTime.h"
#include "ecs/SystemContext.h"
#include "game/ClientReplicationStats.h"
#include "net/SnapshotInterpolationClock.h"
#include "net/Tick.h"

ClientAdvanceInterpolationClockSystem::ClientAdvanceInterpolationClockSystem() :
    System("ClientAdvanceInterpolationClock", 0, 0)
{
}

void ClientAdvanceInterpolationClockSystem::Run(const SystemContext& context)
{
    const auto& [seconds] = context.Get<DeltaTime>();
    const auto& maxSnapshotTick = context.Get<NET::MaxSnapshotTick>();
    auto& clock = context.Get<NET::SnapshotInterpolationClock>();
    auto& replicaStats = context.Get<ClientReplicationStats>();


    const float deltaServerTicks = seconds / FixedStep::kFixedTimeStep;
    auto [rate, reset] = NET::AdvanceInterpolationTick(clock, maxSnapshotTick, deltaServerTicks);

    replicaStats.rateMax = std::max(replicaStats.rateMax, rate);
    replicaStats.rateMin = std::min(replicaStats.rateMin, rate);
    if (reset) replicaStats.resets++;
}

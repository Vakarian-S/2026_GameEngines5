#include "game/systems/netcode/client/ClientPrintConnectionStatsSystem.h"

#include <iomanip>
#include <iostream>
#include <optional>

#include "ecs/DeltaTime.h"
#include "ecs/SystemContext.h"
#include "net/ClientConnection.h"
#include "net/ConnectionStats.h"
#include "net/Tick.h"

ClientPrintConnectionStatsSystem::ClientPrintConnectionStatsSystem() :
    System("ClientPrintConnectionStats", 0, 0)
{
}

void ClientPrintConnectionStatsSystem::Run(const SystemContext& context)
{
    secondsSincePrint += context.Get<DeltaTime>().seconds;
    if (secondsSincePrint < 1.0f) return;
    secondsSincePrint = 0.0f;

    auto& maxSnapshotTick = context.Get<NET::MaxSnapshotTick>();
    const std::uint32_t droppedOld = maxSnapshotTick.droppedOld;
    /* Reset every second, printed or not, so the count always covers one second */
    maxSnapshotTick.droppedOld = 0;

    const std::optional<NET::ConnectionStats> stats = context.Get<NET::ClientConnection>().GetConnectionStats();
    /* GNS reads delivery as -1 until its first 5 s window ends, so the line starts about 5 s after connecting */
    if (!stats || stats->deliveredLocal < 0.0f) return;

    std::cout << std::fixed << std::setprecision(1)
        << "[Net] ping " << stats->pingMs << " ms"
        << " | loss in " << (1.0f - stats->deliveredLocal) * 100.0f << "%"
        << " | in " << stats->inBytesPerSecond / 1000.0f << " KB/s out " << stats->outBytesPerSecond / 1000.0f << " KB/s"
        << " | dropped old " << droppedOld << "\n"
        << std::defaultfloat;
}

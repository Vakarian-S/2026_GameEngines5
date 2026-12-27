#include "game/systems/netcode/server/ServerPrintNetStatsSystem.h"

#include <iomanip>
#include <iostream>
#include <optional>

#include "core/time/FixedStep.h"
#include "ecs/SystemContext.h"
#include "game/Components.h"
#include "net/ConnectionStats.h"
#include "net/ServerSocket.h"

namespace
{
    /** Ticks between two rounds of [Net] and [Input] lines. 60 ticks is one second */
    constexpr std::uint64_t kPrintIntervalTicks = 60;
}

ServerPrintNetStatsSystem::ServerPrintNetStatsSystem(World& world) :
    System("ServerPrintNetStats", COMPONENTS::MaskOf<ConnectionComponent, AuthorizedConnectionTag>(),
           COMPONENTS::MaskOf<InputTickComponent>()),
    connections(world, COMPONENTS::MaskOf<ConnectionComponent, AuthorizedConnectionTag>()),
    players(world, COMPONENTS::MaskOf<InputTickComponent>())
{
}

void ServerPrintNetStatsSystem::Run(const SystemContext& context)
{
    if (context.Get<FixedTickCount>().ticks % kPrintIntervalTicks != 0) return;

    /* =============== [Net] lines =============== */
    const auto& socket = context.Get<NET::ServerSocket>();
    float totalOutBytesPerSecond = 0.0f;
    bool printedAny = false;
    connections.ForEachChunk([&socket, &totalOutBytesPerSecond, &printedAny](ChunkView chunk)
    {
        const Entity* entities = chunk.Entities();
        const ConnectionComponent* connectionColumn = chunk.Column<ConnectionComponent>();
        for (std::uint32_t row = 0; row < chunk.Count(); ++row)
        {
            const std::optional<NET::ConnectionStats> stats =
                socket.GetConnectionStats(connectionColumn[row].gnsConnectionHandle);
            /* GNS reads delivery as -1 until its first 5 s window ends, so a new connection's line waits */
            if (!stats || stats->deliveredLocal < 0.0f) continue;

            std::cout << std::fixed << std::setprecision(1)
                << "[Net] connection " << entities[row].index << ":" << entities[row].version
                << " | ping " << stats->pingMs << " ms"
                << " | loss in " << (1.0f - stats->deliveredLocal) * 100.0f << "%"
                << " | in " << stats->inBytesPerSecond / 1000.0f << " KB/s out "
                << stats->outBytesPerSecond / 1000.0f << " KB/s\n"
                << std::defaultfloat;
            totalOutBytesPerSecond += stats->outBytesPerSecond;
            printedAny = true;
        }
    });
    if (printedAny)
    {
        std::cout << std::fixed << std::setprecision(1)
            << "[Net] all clients | out " << totalOutBytesPerSecond / 1000.0f << " KB/s\n"
            << std::defaultfloat;
    }

    /* =============== [Input] lines =============== */
    players.ForEachChunk([](ChunkView chunk)
    {
        const Entity* entities = chunk.Entities();
        InputTickComponent* inputTicks = chunk.Column<InputTickComponent>();
        for (std::uint32_t row = 0; row < chunk.Count(); ++row)
        {
            std::cout << "[Input] player " << entities[row].index << ":" << entities[row].version
                << " | missed " << inputTicks[row].missedTicks
                << " | longest run " << inputTicks[row].longestMissRun << "\n";
            inputTicks[row].missedTicks = 0;
            inputTicks[row].longestMissRun = 0;
        }
    });
}

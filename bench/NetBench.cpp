/*
 * NetBench: one server World and 8 client Worlds in one process, over GNS loopback, at real time.
 *
 * E8.6 of the networking plan. Every 8-player number in E7 was an estimate; this program measures them.
 * The server runs BossFightScene's server systems, with a boss and 23 plain entities standing in for the
 * scenery. Each client runs BossFightScene's client Update systems, the interpolation clock included, and
 * sends an input every fixed step: it walks a circle and aims outward, so every player fires all the time
 * and the snapshot stays full.
 *
 * It measures over the last 5 s of a 10 s run, after all 8 clients joined, and prints:
 *   - the largest snapshot, in bytes and in packets of the server's first connection
 *   - the server's out KB/s per client and in total, from GNS
 *   - the peak slot table of the server and of client 1
 *   - client 1's held frames and resets, from its [Replicas] lines
 * It passes when every client's out rate is under 256 KB/s, both peaks are under 256, held and resets are
 * 0, and the leak report shows 0 leaked blocks. Not part of run-tests.bat: it takes about 15 s, and its
 * byte counts move from run to run. scripts/check-lag.ps1 runs it.
 *
 * It listens on port 27099, so a game server on 27020 or NetTests on 27098 does not get in the way.
 * x64 only, because it links GNS.
 */

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <memory>
#include <regex>
#include <span>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "Vector.h"
#include "core/Components.h"
#include "core/systems/ExpireLifespansSystem.h"
#include "core/time/FixedStep.h"
#include "ecs/Phase.h"
#include "ecs/Query.h"
#include "ecs/SystemRegistry.h"
#include "ecs/World.h"
#include "game/ClientReplicationStats.h"
#include "game/Components.h"
#include "game/KindVisualTable.h"
#include "game/ReplicationComponents.h"
#include "game/ServerEntityMap.h"
#include "game/systems/ApplyProjectileHitsSystem.h"
#include "game/systems/ClampToArenaSystem.h"
#include "game/systems/DestroyDeadEntitiesSystem.h"
#include "game/systems/FireGunsSystem.h"
#include "game/systems/MoveAlongFigureEightSystem.h"
#include "game/systems/MovePlayersSystem.h"
#include "game/systems/netcode/client/ClientAdvanceInterpolationClockSystem.h"
#include "game/systems/netcode/client/ClientApplySnapshotSystem.h"
#include "game/systems/netcode/client/ClientDestroyGoneReplicasSystem.h"
#include "game/systems/netcode/client/ClientHandleConnectionEventsSystem.h"
#include "game/systems/netcode/client/ClientInterpolateReplicasSystem.h"
#include "game/systems/netcode/client/ClientReceiveNetMessagesSystem.h"
#include "game/systems/netcode/client/ClientShowSpawnedReplicasSystem.h"
#include "game/systems/netcode/server/ServerApplyInputSystem.h"
#include "game/systems/netcode/server/ServerAuthorizeAndCreatePlayerEntitiesSystem.h"
#include "game/systems/netcode/server/ServerHandleConnectionEventsSystem.h"
#include "game/systems/netcode/server/ServerPrintNetStatsSystem.h"
#include "game/systems/netcode/server/ServerReceiveNetMessagesSystem.h"
#include "game/systems/netcode/server/ServerSendSnapshotSystem.h"
#include "net/ClientConnection.h"
#include "net/ConnectionEvents.h"
#include "net/ConnectionStats.h"
#include "net/NetMessageInbox.h"
#include "net/NetMessages.h"
#include "net/NetworkLibrary.h"
#include "net/ServerSocket.h"
#include "net/SnapshotInterpolationClock.h"
#include "net/Tick.h"
#include "physics/Components.h"
#include "physics/systems/UpdatePositionSystem.h"
#include "utils/MemoryMonitor.h"

namespace
{
    /* =============== The run =============== */

    /** The port the bench server listens on */
    constexpr std::uint16_t kPort = 27099;
    /** Clients in the run, the survival game's player count */
    constexpr std::uint32_t kClients = 8;
    /** Server ticks measured after every client joined. 600 ticks is 10 s */
    constexpr std::uint64_t kRunTicks = 600;
    /** The measured window is the run's last 300 ticks, 5 s, so GNS's 5 s rates have filled */
    constexpr std::uint64_t kMeasureFromTick = 300;
    /** Most frames the bench waits for every client to join. 600 frames is 10 s */
    constexpr int kMaxJoinFrames = 600;
    /** Seconds in one frame of the bench loop, the same as one fixed step */
    constexpr float kFrameSeconds = 1.0f / 60.0f;

    /* =============== The pass rules =============== */

    /** Highest out rate per client the bench accepts, in bytes per second. GNS's default send rate cap */
    constexpr float kMaxOutBytesPerClient = 256'000.0f;
    /** The World's slot cap in BossFightScene, kMaxEntities */
    constexpr std::uint32_t kMaxSlots = 256;

    /* =============== BossFightScene's values =============== */

    constexpr MATH::Vec3 kPlayerSpawn = MATH::Vec3(0.0f, -1.45f, 5.0f);
    constexpr float kPlayerSpeed = 6.0f;
    constexpr float kArenaHalfWidth = 14.0f;
    constexpr float kArenaHalfDepth = 10.0f;
    constexpr MATH::Vec3 kBossPathCenter = MATH::Vec3(0.0f, -1.45f, -3.0f);
    constexpr std::uint64_t kBossPeriodTicks = 960;
    constexpr float kBossHalfWidth = 6.0f;
    constexpr float kBossHalfDepth = 2.0f;
    constexpr float kBossColliderRadius = 2.4f;
    /** Far above the scene's 20, so 8 players firing do not kill the boss inside the run */
    constexpr std::int32_t kBossHealth = 1'000'000;
    /** The scene's floor, walls, columns and torches: entities that take slots but are not replicated */
    constexpr int kSceneryEntities = 23;
    /** Ticks each player walks one of the 8 directions before it turns. 8 turns of 15 ticks make a 2 s circle */
    constexpr std::uint32_t kTicksPerTurn = 15;

    /** The 8 directions clockwise as seen from above, starting with up (-z) */
    constexpr std::uint8_t kMoveDirections[8] = {
        NET::kInputMoveUp, NET::kInputMoveUp | NET::kInputMoveRight, NET::kInputMoveRight,
        NET::kInputMoveDown | NET::kInputMoveRight, NET::kInputMoveDown, NET::kInputMoveDown | NET::kInputMoveLeft,
        NET::kInputMoveLeft, NET::kInputMoveUp | NET::kInputMoveLeft,
    };
    /** The same 8 directions as aim bits, in the same order */
    constexpr std::uint8_t kAimDirections[8] = {
        NET::kInputAimUp, NET::kInputAimUp | NET::kInputAimRight, NET::kInputAimRight,
        NET::kInputAimDown | NET::kInputAimRight, NET::kInputAimDown, NET::kInputAimDown | NET::kInputAimLeft,
        NET::kInputAimLeft, NET::kInputAimUp | NET::kInputAimLeft,
    };

    /** Prints the leak report when the process ends, after GNS frees its globals, as Main.cpp does */
    struct LeakReportAtExit
    {
        /** The counters when main started, so the runtime's allocations before main are not counted */
        MemoryStats baseline{};

        ~LeakReportAtExit() { MemoryMonitor::ReportLeaks(baseline); }
    };

    LeakReportAtExit leakReportAtExit;

    /** One program's World and systems, as its scene holds them, and everything its systems printed */
    struct Side
    {
        World world{WorldConfig{kMaxSlots, 256 * 1024}};
        SystemRegistry systems{world};
        /** What this side's systems printed */
        std::ostringstream log;
        /** The phase this side's systems run in: Fixed on the server, Update on a client */
        Phase phase;
        /** Fixed steps this side has run, set before each Fixed run as the application sets it */
        std::uint64_t fixedTicks = 0;

        explicit Side(const Phase phase_) : phase(phase_)
        {
            world.GetResources().Insert<NET::ConnectionEventQueue>();
        }

        /** Runs this side's phase once, with std::cout sent to log */
        void Run()
        {
            if (phase == Phase::Fixed) world.GetResources().Set<FixedTickCount>({.ticks = ++fixedTicks});
            std::streambuf* console = std::cout.rdbuf(log.rdbuf());
            systems.RunPhase(phase, kFrameSeconds);
            std::cout.rdbuf(console);
        }
    };

    /** @return a server side with BossFightScene's server systems, a boss and the scenery's slots */
    std::unique_ptr<Side> MakeServer()
    {
        auto server = std::make_unique<Side>(Phase::Fixed);
        World& world = server->world;
        world.GetResources().Insert<NET::ServerSocket>(kPort);
        world.GetResources().Insert<NET::NetMessageInbox<NET::RequestConnectionNetMessage>>();
        world.GetResources().Insert<NET::NetMessageInbox<NET::InputNetMessage>>();

        const GunComponent gun{
            .projectileSpeed = 15.0f, .lifetimeTicks = 90, .cooldownTicks = 12, .projectileDamage = 1,
            .projectileScale = 0.3f, .projectileRenderable = {},
        };
        SystemRegistry& systems = server->systems;
        systems.Add(Phase::Fixed, std::make_unique<ServerHandleConnectionEventsSystem>(world, kClients));
        systems.Add(Phase::Fixed, std::make_unique<ServerReceiveNetMessagesSystem>());
        systems.Add(Phase::Fixed, std::make_unique<ServerAuthorizeAndCreatePlayerEntitiesSystem>(world, kPlayerSpawn, gun));
        systems.Add(Phase::Fixed, std::make_unique<ServerApplyInputSystem>(world));
        systems.Add(Phase::Fixed, std::make_unique<MoveAlongFigureEightSystem>(world));
        systems.Add(Phase::Fixed, std::make_unique<MovePlayersSystem>(world, kPlayerSpeed));
        systems.Add(Phase::Fixed, std::make_unique<UpdatePositionSystem>(world));
        systems.Add(Phase::Fixed, std::make_unique<ClampToArenaSystem>(world, kArenaHalfWidth, kArenaHalfDepth));
        systems.Add(Phase::Fixed, std::make_unique<FireGunsSystem>(world));
        systems.Add(Phase::Fixed, std::make_unique<ExpireLifespansSystem>(world));
        systems.Add(Phase::Fixed, std::make_unique<ApplyProjectileHitsSystem>(world));
        systems.Add(Phase::Fixed, std::make_unique<DestroyDeadEntitiesSystem>(world));
        systems.Add(Phase::Fixed, std::make_unique<ServerSendSnapshotSystem>(world));
        systems.Add(Phase::Fixed, std::make_unique<ServerPrintNetStatsSystem>(world));

        for (int i = 0; i < kSceneryEntities; ++i) world.CreateEntity(TransformComponent{});
        const TransformComponent bossTransform{.position = kBossPathCenter};
        world.CreateEntity(
            bossTransform,
            PreviousStepTransformComponent{.transform = bossTransform},
            FigureEightPathComponent{kBossPathCenter, kBossPeriodTicks, kBossHalfWidth, kBossHalfDepth},
            BossTag{},
            PHYSICS::SphereColliderComponent{.radius = kBossColliderRadius},
            HealthComponent{.points = kBossHealth},
            ReplicatedComponent{.kind = ReplicatedKind::Boss}
        );
        return server;
    }

    /** @return a client side with BossFightScene's client Update systems, the interpolation clock included */
    std::unique_ptr<Side> MakeClient()
    {
        auto client = std::make_unique<Side>(Phase::Update);
        World& world = client->world;
        world.GetResources().Insert<NET::ClientConnection>("127.0.0.1:" + std::to_string(kPort));
        world.GetResources().Insert<NET::NetMessageInbox<NET::SnapshotNetMessage>>();
        world.GetResources().Insert<ServerEntityMap>();
        world.GetResources().Insert<NET::MaxSnapshotTick>();
        world.GetResources().Insert<NET::SnapshotInterpolationClock>();
        world.GetResources().Insert<NET::SnapshotInterpolationEnabled>();
        world.GetResources().Insert<ClientReplicationStats>();
        /* No meshes in a bench, so every kind draws nothing, with the scene's scales */
        world.GetResources().Insert<KindVisualTable>(KindVisualTable{.visuals = {{
            {.renderable = {}, .scale = 1.0f}, {.renderable = {}, .scale = 1.0f}, {.renderable = {}, .scale = 0.3f}
        }}});
        SystemRegistry& systems = client->systems;
        systems.Add(Phase::Update, std::make_unique<ClientHandleConnectionEventsSystem>(world));
        systems.Add(Phase::Update, std::make_unique<ClientReceiveNetMessagesSystem>());
        systems.Add(Phase::Update, std::make_unique<ClientApplySnapshotSystem>(world));
        systems.Add(Phase::Update, std::make_unique<ClientAdvanceInterpolationClockSystem>());
        systems.Add(Phase::Update, std::make_unique<ClientInterpolateReplicasSystem>(world));
        systems.Add(Phase::Update, std::make_unique<ClientShowSpawnedReplicasSystem>(world));
        systems.Add(Phase::Update, std::make_unique<ClientDestroyGoneReplicasSystem>(world));
        return client;
    }

    /** @return the number of lines in text that start with prefix */
    std::size_t CountLines(const std::string& text, const std::string& prefix)
    {
        std::size_t count = 0;
        std::istringstream lines(text);
        for (std::string line; std::getline(lines, line);)
        {
            if (line.rfind(prefix, 0) == 0) ++count;
        }
        return count;
    }

    /** @return the GNS handle of every authorized connection the server holds */
    std::vector<std::uint32_t> ServerHandles(World& world)
    {
        std::vector<std::uint32_t> handles;
        Query query(world, COMPONENTS::MaskOf<ConnectionComponent, AuthorizedConnectionTag>());
        query.ForEachChunk([&handles](ChunkView chunk)
        {
            const ConnectionComponent* connections = chunk.Column<ConnectionComponent>();
            for (std::uint32_t row = 0; row < chunk.Count(); ++row) handles.push_back(connections[row].gnsConnectionHandle);
        });
        return handles;
    }
}

int main()
{
    leakReportAtExit.baseline = MemoryMonitor::GetStats();
    std::cout << "NetBench: 1 server and " << kClients << " clients over loopback, " << kRunTicks
        << " ticks measured, the last " << kRunTicks - kMeasureFromTick << " of them for the numbers\n\n";

    bool passed = true;
    {
        /* First, so it is destroyed last: no socket or connection outlives GNS */
        NET::NetworkLibrary library;
        const std::unique_ptr<Side> server = MakeServer();
        std::vector<std::unique_ptr<Side>> clients;
        for (std::uint32_t i = 0; i < kClients; ++i) clients.push_back(MakeClient());
        std::vector<std::uint32_t> inputTicks(kClients, 0);

        using Clock = std::chrono::steady_clock;
        Clock::time_point nextFrame = Clock::now();
        /* One frame: GNS's events to every World, one server tick, one input and one Update per client */
        const auto frame = [&]
        {
            const std::span<const NET::ConnectionEvent> events = library.PollConnectionEvents();
            for (const std::unique_ptr<Side>& side : clients)
            {
                auto& queue = side->world.GetResources().Get<NET::ConnectionEventQueue>();
                queue.events.insert(queue.events.end(), events.begin(), events.end());
            }
            auto& serverQueue = server->world.GetResources().Get<NET::ConnectionEventQueue>();
            serverQueue.events.insert(serverQueue.events.end(), events.begin(), events.end());

            server->Run();
            for (std::uint32_t i = 0; i < kClients; ++i)
            {
                /* Each client starts its circle at its own turn, so the players spread out */
                const std::uint32_t tick = ++inputTicks[i];
                const std::uint32_t turn = (tick / kTicksPerTurn + i) % 8;
                const std::uint8_t held = kMoveDirections[turn] | kAimDirections[(turn + 6) % 8];
                auto& connection = clients[i]->world.GetResources().Get<NET::ClientConnection>();
                connection.Send(NET::WriteNetMessage(NET::InputNetMessage{tick, held}), NET::NetSendMode::Unreliable);
                clients[i]->Run();
            }
            nextFrame += std::chrono::microseconds(16'667);
            std::this_thread::sleep_until(nextFrame);
        };

        /* =============== Join =============== */
        int joinFrames = 0;
        while (ServerHandles(server->world).size() < kClients && joinFrames < kMaxJoinFrames)
        {
            frame();
            ++joinFrames;
        }
        const std::size_t joined = ServerHandles(server->world).size();
        std::cout << "joined: " << joined << " of " << kClients << " clients after " << joinFrames << " frames\n";
        if (joined < kClients) passed = false;

        /* =============== Run =============== */
        std::size_t largestSnapshotBytes = 0;
        std::vector<float> peakOutPerClient;
        float peakOutTotal = 0.0f;
        std::size_t client1LogAtMeasure = 0;
        const std::vector<std::uint32_t> handles = ServerHandles(server->world);
        auto& socket = server->world.GetResources().Get<NET::ServerSocket>();
        const std::int32_t packetBytes = handles.empty() ? 0 : socket.GetMaxUnfragmentedBytes(handles.front());
        peakOutPerClient.assign(handles.size(), 0.0f);

        for (std::uint64_t tick = 1; tick <= kRunTicks; ++tick)
        {
            frame();
            if (tick < kMeasureFromTick) continue;
            if (tick == kMeasureFromTick) client1LogAtMeasure = clients.front()->log.str().size();

            const auto& [inbox] = clients.front()->world.GetResources().Get<NET::NetMessageInbox<NET::SnapshotNetMessage>>();
            for (const auto& entry : inbox)
                largestSnapshotBytes = std::max(largestSnapshotBytes, NET::WriteNetMessage(entry.message).size());

            if (tick % 60 != 0) continue;
            float total = 0.0f;
            for (std::size_t c = 0; c < handles.size(); ++c)
            {
                const std::optional<NET::ConnectionStats> stats = socket.GetConnectionStats(handles[c]);
                if (!stats) continue;
                peakOutPerClient[c] = std::max(peakOutPerClient[c], stats->outBytesPerSecond);
                total += stats->outBytesPerSecond;
            }
            peakOutTotal = std::max(peakOutTotal, total);
        }

        /* =============== Results =============== */
        const std::uint32_t serverPeak = server->world.Snapshot().slotTableSize;
        const std::uint32_t client1Peak = clients.front()->world.Snapshot().slotTableSize;
        const std::string measuredLog = clients.front()->log.str().substr(client1LogAtMeasure);
        std::uint32_t held = 0;
        std::uint32_t resets = 0;
        const std::regex replicasLine(R"(held (\d+) \| resets (\d+))");
        for (std::sregex_iterator it(measuredLog.begin(), measuredLog.end(), replicasLine), end; it != end; ++it)
        {
            held += static_cast<std::uint32_t>(std::stoul((*it)[1].str()));
            resets += static_cast<std::uint32_t>(std::stoul((*it)[2].str()));
        }
        const std::size_t replicasLines = CountLines(measuredLog, "[Replicas]");
        const float worstOut = peakOutPerClient.empty()
                                   ? 0.0f
                                   : *std::ranges::max_element(peakOutPerClient);
        const std::size_t packets = packetBytes > 0
                                        ? (largestSnapshotBytes + packetBytes - 1) / static_cast<std::size_t>(packetBytes)
                                        : 0;
        const std::size_t replicated = (largestSnapshotBytes > 7) ? (largestSnapshotBytes - 7) / 37 : 0;

        std::cout << "largest snapshot: " << largestSnapshotBytes << " bytes, about " << replicated
            << " entities, " << packets << " packet(s) of " << packetBytes << " bytes\n";
        std::cout.setf(std::ios::fixed);
        std::cout.precision(1);
        std::cout << "server out: " << worstOut / 1000.0f << " KB/s for the busiest client, "
            << peakOutTotal / 1000.0f << " KB/s to all " << handles.size() << "\n";
        std::cout.unsetf(std::ios::fixed);
        std::cout << "peak slots: server " << serverPeak << ", client 1 " << client1Peak << ", of " << kMaxSlots << "\n";
        std::cout << "client 1: held " << held << ", resets " << resets << ", over " << replicasLines
            << " [Replicas] lines\n";
        std::cout << "server [Input] lines in the run: " << CountLines(server->log.str(), "[Input]") << "\n\n";

        const auto check = [&passed](const char* what, const bool held_)
        {
            std::cout << (held_ ? "  pass  " : "  FAIL  ") << what << "\n";
            if (!held_) passed = false;
        };
        check("all 8 clients joined", joined == kClients);
        check("every client's out rate is under 256 KB/s", worstOut > 0.0f && worstOut < kMaxOutBytesPerClient);
        check("the server's and client 1's peak slots are under 256", serverPeak < kMaxSlots && client1Peak < kMaxSlots);
        check("client 1 held 0 frames and reset 0 times", replicasLines > 0 && held == 0 && resets == 0);
        /* E7.4 expects 3 packets at 8 players, so a split is information, not a failure */
        std::cout << "  info  the server " << (server->log.str().find("spans several packets") == std::string::npos
                                                  ? "never printed" : "printed")
            << " the split warning\n";
    }

    std::cout << "\n" << (passed ? "NETBENCH PASSED" : "NETBENCH FAILED") << "\n";
    return passed ? 0 : 1;
}

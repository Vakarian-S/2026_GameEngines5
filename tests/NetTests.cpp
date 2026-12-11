/*
 * Joining and leaving over GNS, with a server World and two client Worlds in one program.
 *
 * x64 only, because it links GNS. Each World gets every connection event, as the applications
 * hand them over, so each World's systems must pick out their own. Each World's prints go to
 * its own log, so the checks can read what each side said.
 *
 * Players are named by their server entity, index:version. The test reads each name from the
 * Welcome a client printed, so it never depends on which slot the World hands out.
 *
 * The test server fires guns as BossFightScene's server does, so a client's aim spawns a projectile
 * that reaches both client Worlds.
 *
 * It listens on port 27098, so a game server on the default port 27020 does not get in the way.
 *
 * One program, one test: it counts its own checks and returns non zero if any of them fail.
 */

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <initializer_list>
#include <iostream>
#include <memory>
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
#include "game/Components.h"
#include "game/KindVisualTable.h"
#include "game/ReplicationComponents.h"
#include "game/ServerEntityMap.h"
#include "game/systems/FireGunsSystem.h"
#include "game/systems/netcode/client/ClientApplySnapshotSystem.h"
#include "game/systems/netcode/client/ClientPrintConnectionStatsSystem.h"
#include "game/systems/netcode/server/ServerHandleConnectionEventsSystem.h"
#include "game/systems/netcode/server/ServerAuthorizeAndCreatePlayerEntitiesSystem.h"
#include "game/systems/netcode/client/ClientReceiveNetMessagesSystem.h"
#include "game/systems/netcode/client/ClientHandleConnectionEventsSystem.h"
#include "game/systems/netcode/server/ServerApplyInputSystem.h"
#include "game/systems/netcode/server/ServerReceiveNetMessagesSystem.h"
#include "game/systems/netcode/server/ServerPrintNetStatsSystem.h"
#include "game/systems/netcode/server/ServerSendSnapshotSystem.h"
#include "net/ClientConnection.h"
#include "net/ConnectionEvents.h"
#include "net/NetMessageInbox.h"
#include "net/NetMessages.h"
#include "net/NetworkLibrary.h"
#include "net/Tick.h"
#include "net/ServerSocket.h"

namespace
{
    int checks = 0;
    int failures = 0;

    constexpr const char* Pass = "\x1b[1;32m";
    constexpr const char* Fail = "\x1b[1;91m";
    constexpr const char* Reset = "\x1b[0m";

    /** The port the test server listens on */
    constexpr std::uint16_t kPort = 27098;
    /** Most frames a step waits for its answer. 300 frames of 10 ms is 3 s */
    constexpr int kMaxFrames = 300;
    /** The test server's player cap. Small, so the full case needs only two clients */
    constexpr std::uint32_t kMaxPlayers = 2;
    /** The test server's spawn point. Not the origin, so a player left at (0, 0, 0) fails the check */
    constexpr MATH::Vec3 kPlayerSpawn = MATH::Vec3(0.0f, 1.0f, 5.0f);
    /** Ticks between two shots of the test gun, the same as BossFightScene's gun */
    constexpr std::uint64_t kGunCooldownTicks = 12;
    /** The gun the test server gives each player. No mesh in a test, so its projectiles draw nothing */
    const GunComponent kPlayerGun{
        .projectileSpeed = 15.0f,
        .lifetimeTicks = 90,
        .cooldownTicks = kGunCooldownTicks,
        .projectileDamage = 1,
        .projectileScale = 0.3f,
        .projectileRenderable = {},
    };

    /** Prints one named expectation, and remembers whether it held. */
    void Check(const char* what, const bool held)
    {
        ++checks;
        if (!held) ++failures;
        std::cout << (held ? "  pass  " : "  FAIL  ") << what << "\n";
    }

    /** One program's World and systems, as its scene holds them, and everything its systems printed */
    struct Side
    {
        World world{WorldConfig{64, 256 * 1024}};
        SystemRegistry systems{world};
        /** What this side's systems printed */
        std::ostringstream log;
        /** The phase this side's network systems run in: Fixed on the server, Update on a client */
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
            try
            {
                systems.RunPhase(phase, 1.0f / 60.0f);
            }
            catch (...)
            {
                std::cout.rdbuf(console);
                throw;
            }
            std::cout.rdbuf(console);
        }

        /** @return how many times text appears in this side's log */
        [[nodiscard]] std::size_t Count(const std::string& text) const
        {
            const std::string all = log.str();
            std::size_t count = 0;
            for (std::size_t at = all.find(text); at != std::string::npos; at = all.find(text, at + text.size())) ++count;
            return count;
        }

        /** @return the word that follows the last prefix in this side's log, or empty when the prefix is missing */
        [[nodiscard]] std::string LastWordAfter(const std::string& prefix) const
        {
            const std::string all = log.str();
            const std::size_t at = all.rfind(prefix);
            if (at == std::string::npos) return {};
            const std::size_t start = at + prefix.size();
            const std::size_t end = all.find_first_of(" \n", start);
            return all.substr(start, end == std::string::npos ? std::string::npos : end - start);
        }
    };

    /** @return a server side, built as BossFightScene builds one, with a cap of kMaxPlayers */
    std::unique_ptr<Side> MakeServer()
    {
        auto server = std::make_unique<Side>(Phase::Fixed);
        server->world.GetResources().Insert<NET::ServerSocket>(kPort);
        server->world.GetResources().Insert<NET::NetMessageInbox<NET::RequestConnectionNetMessage>>();
        server->world.GetResources().Insert<NET::NetMessageInbox<NET::InputNetMessage>>();
        server->systems.Add(Phase::Fixed, std::make_unique<ServerHandleConnectionEventsSystem>(server->world, kMaxPlayers));
        server->systems.Add(Phase::Fixed, std::make_unique<ServerReceiveNetMessagesSystem>());
        server->systems.Add(Phase::Fixed, std::make_unique<ServerAuthorizeAndCreatePlayerEntitiesSystem>(server->world, kPlayerSpawn, kPlayerGun));
        server->systems.Add(Phase::Fixed, std::make_unique<ServerApplyInputSystem>(server->world));
        /* After the input, so an aim fires in the tick it arrives, as BossFightScene orders them */
        server->systems.Add(Phase::Fixed, std::make_unique<FireGunsSystem>(server->world));
        server->systems.Add(Phase::Fixed, std::make_unique<ExpireLifespansSystem>(server->world));
        /* Last, as BossFightScene adds it */
        server->systems.Add(Phase::Fixed, std::make_unique<ServerSendSnapshotSystem>(server->world));
        server->systems.Add(Phase::Fixed, std::make_unique<ServerPrintNetStatsSystem>(server->world));
        return server;
    }

    /** @return the entity a log name such as "26:1" names, or Entity{} when the name does not parse */
    Entity EntityFromName(const std::string& name)
    {
        const std::size_t colon = name.find(':');
        if (colon == std::string::npos) return Entity{};
        try
        {
            return Entity{
                .index = static_cast<std::uint32_t>(std::stoul(name.substr(0, colon))),
                .version = static_cast<std::uint32_t>(std::stoul(name.substr(colon + 1)))
            };
        }
        catch (const std::exception&)
        {
            return Entity{};
        }
    }

    /** @return the move direction's x of the player a log name names, or -99 when it has no command */
    float MoveXOf(World& world, const std::string& name)
    {
        const PlayerCommandComponent* command = world.GetComponent<PlayerCommandComponent>(EntityFromName(name));
        return command ? command->moveDirection.x : -99.0f;
    }

    /** @return a client side connecting to the test server, built as BossFightScene builds one */
    std::unique_ptr<Side> MakeClient()
    {
        auto client = std::make_unique<Side>(Phase::Update);
        client->world.GetResources().Insert<NET::ClientConnection>("127.0.0.1:" + std::to_string(kPort));
        client->world.GetResources().Insert<NET::NetMessageInbox<NET::SnapshotNetMessage>>();
        client->world.GetResources().Insert<ServerEntityMap>();
        client->world.GetResources().Insert<NET::MaxSnapshotTick>();
        /* No meshes in a test, so every kind draws nothing, with the scene's scales */
        client->world.GetResources().Insert<KindVisualTable>(KindVisualTable{.visuals = {{
            {.renderable = {}, .scale = 1.0f}, {.renderable = {}, .scale = 3.0f}, {.renderable = {}, .scale = 0.3f}
        }}});
        client->systems.Add(Phase::Update, std::make_unique<ClientHandleConnectionEventsSystem>(client->world));
        client->systems.Add(Phase::Update, std::make_unique<ClientReceiveNetMessagesSystem>());
        client->systems.Add(Phase::Update, std::make_unique<ClientApplySnapshotSystem>(client->world));
        client->systems.Add(Phase::Update, std::make_unique<ClientPrintConnectionStatsSystem>());
        return client;
    }

    /** Every event the test has polled, so a bare ClientConnection with no World can be checked too */
    std::vector<NET::ConnectionEvent> seenEvents;

    /**
     * Polls GNS, hands every event to every side, and runs each side, once per frame
     * @return true once done() returns true, false after maxFrames frames
     */
    template <typename Done>
    bool Pump(NET::NetworkLibrary& library, const std::vector<Side*>& sides, Done done, const int maxFrames = kMaxFrames)
    {
        for (int frame = 0; frame < maxFrames; ++frame)
        {
            const std::span<const NET::ConnectionEvent> events = library.PollConnectionEvents();
            seenEvents.insert(seenEvents.end(), events.begin(), events.end());
            for (Side* side : sides)
            {
                auto& queue = side->world.GetResources().Get<NET::ConnectionEventQueue>();
                queue.events.insert(queue.events.end(), events.begin(), events.end());
            }
            for (Side* side : sides) side->Run();
            if (done()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return false;
    }

    /** @return how many entities in world match mask */
    std::uint32_t CountMatching(World& world, const ComponentMask mask)
    {
        Query query(world, mask);
        return query.Count();
    }

    /** @return how many replicas a client holds that are not marked gone */
    std::uint32_t CountLiveReplicas(World& world)
    {
        std::uint32_t live = 0;
        Query query(world, COMPONENTS::MaskOf<ServerEntityComponent>());
        query.ForEachChunk([&live](ChunkView chunk)
        {
            const ServerEntityComponent* ids = chunk.Column<ServerEntityComponent>();
            for (std::uint32_t row = 0; row < chunk.Count(); ++row)
            {
                if (ids[row].goneTick == 0) ++live;
            }
        });
        return live;
    }

    /** @return how many entities the server replicates as projectiles */
    std::uint32_t CountServerProjectiles(World& world)
    {
        std::uint32_t projectiles = 0;
        Query query(world, COMPONENTS::MaskOf<ReplicatedComponent>());
        query.ForEachChunk([&projectiles](ChunkView chunk)
        {
            const ReplicatedComponent* replicated = chunk.Column<ReplicatedComponent>();
            for (std::uint32_t row = 0; row < chunk.Count(); ++row)
            {
                if (replicated[row].kind == ReplicatedKind::Projectile) ++projectiles;
            }
        });
        return projectiles;
    }

    /** @return how many projectile replicas a client holds hidden, waiting for their first tick */
    std::uint32_t CountHiddenProjectileReplicas(World& world)
    {
        std::uint32_t hidden = 0;
        Query query(world, COMPONENTS::MaskOf<PendingSpawnComponent>());
        query.ForEachChunk([&hidden](ChunkView chunk)
        {
            const PendingSpawnComponent* pending = chunk.Column<PendingSpawnComponent>();
            for (std::uint32_t row = 0; row < chunk.Count(); ++row)
            {
                if (pending[row].kind == ReplicatedKind::Projectile) ++hidden;
            }
        });
        return hidden;
    }

    /** @return the tick a player's gun can fire again, or 0 when the player has no gun */
    std::uint64_t ReadyTickOf(World& world, const std::string& name)
    {
        const GunComponent* gun = world.GetComponent<GunComponent>(EntityFromName(name));
        return gun ? gun->readyTick : 0;
    }

    /** @return how many players the server holds: entities owned by a connection */
    std::uint32_t CountPlayers(World& world)
    {
        return CountMatching(world, COMPONENTS::MaskOf<OwningConnectionComponent>());
    }

    /** @return how many connection entities the server holds */
    std::uint32_t CountConnections(World& world)
    {
        return CountMatching(world, COMPONENTS::MaskOf<ConnectionComponent>());
    }

    /** @return the first polled event that moved connection into state, or null */
    const NET::ConnectionEvent* FindEvent(const std::uint32_t connection, const NET::ConnectionState state)
    {
        for (const NET::ConnectionEvent& event : seenEvents)
        {
            if (event.gnsConnectionHandle == connection && event.state == state) return &event;
        }
        return nullptr;
    }

    /** @return true once the bare connection has seen Connected */
    bool IsConnected(const NET::ClientConnection& connection)
    {
        return FindEvent(connection.GetServerConnectionHandle(), NET::ConnectionState::Connected) != nullptr;
    }

    /** @return the reason the server gave when it closed the bare connection, or empty when it has not */
    std::string CloseReason(const NET::ClientConnection& connection)
    {
        const NET::ConnectionEvent* close = FindEvent(connection.GetServerConnectionHandle(), NET::ConnectionState::ClosedByPeer);
        return close ? std::string(close->endMessage.data()) : std::string{};
    }
}

int main()
{
    std::cout << "NetTests\n\n";
    try
    {
        /* First, so it is destroyed last: no socket or connection outlives GNS */
        NET::NetworkLibrary library;
        const std::unique_ptr<Side> server = MakeServer();
        World& serverWorld = server->world;

        std::cout << "TEST CASE: client A joins\n";
        std::unique_ptr<Side> clientA = MakeClient();
        /* Clients log nothing on a Welcome, so each player's name comes from the server's join line */
        const bool aJoined = Pump(library, {server.get(), clientA.get()}, [&]
        {
            return server->Count("joined as player") == 1;
        });
        const std::string nameA = server->LastWordAfter("joined as player ");
        Check("the server spawns A's player", aJoined);
        Check("the join line names A's player by its live entity", serverWorld.DoesEntityExist(EntityFromName(nameA)));
        Check("the server holds one connection and one player",
              CountConnections(serverWorld) == 1 && CountPlayers(serverWorld) == 1);
        const TransformComponent* spawnA = serverWorld.GetComponent<TransformComponent>(EntityFromName(nameA));
        Check("A's player spawns at the spawn point the scene passes, (0, 1, 5)",
              spawnA && spawnA->position.x == kPlayerSpawn.x && spawnA->position.y == kPlayerSpawn.y &&
              spawnA->position.z == kPlayerSpawn.z);
        const ReplicatedComponent* replicatedA = serverWorld.GetComponent<ReplicatedComponent>(EntityFromName(nameA));
        Check("A's player is replicated as a Player", replicatedA && replicatedA->kind == ReplicatedKind::Player);
        Check("A's player has a gun", serverWorld.GetComponent<GunComponent>(EntityFromName(nameA)) != nullptr);

        std::cout << "\nTEST CASE: client B joins\n";
        std::unique_ptr<Side> clientB = MakeClient();
        const bool bJoined = Pump(library, {server.get(), clientA.get(), clientB.get()}, [&]
        {
            return server->Count("joined as player") == 2;
        });
        const std::string nameB = server->LastWordAfter("joined as player ");
        Check("the server spawns B's player", bJoined);
        Check("B's player has its own name", !nameB.empty() && nameB != nameA);
        /* Run a few more frames, so the Welcome and PlayerJoined messages reach the clients */
        Pump(library, {server.get(), clientA.get(), clientB.get()}, [] { return false; }, 10);
        Check("neither client drops the Welcome or the PlayerJoined",
              clientA->Count("dropped a message") == 0 && clientB->Count("dropped a message") == 0);
        Check("the server holds two connections and two players",
              CountConnections(serverWorld) == 2 && CountPlayers(serverWorld) == 2);
        Check("each client sent one Hello, though every World saw every event",
              clientA->Count("sending Hello") == 1 && clientB->Count("sending Hello") == 1);

        std::cout << "\nTEST CASE: the server sends each client a snapshot of every player\n";
        {
            /* The sorter clears the inbox each frame, so the check reads it right after the frame that filled it */
            const auto& [inboxA] = clientA->world.GetResources().Get<NET::NetMessageInbox<NET::SnapshotNetMessage>>();
            const auto& [inboxB] = clientB->world.GetResources().Get<NET::NetMessageInbox<NET::SnapshotNetMessage>>();
            bool bGotOne = false;
            const bool aGotOne = Pump(library, {server.get(), clientA.get(), clientB.get()}, [&]
            {
                bGotOne = bGotOne || !inboxB.empty();
                return !inboxA.empty() && inboxA.back().message.entries.size() == 2 && bGotOne;
            });
            Check("both clients receive a snapshot listing two entities", aGotOne);
            if (aGotOne)
            {
                const NET::SnapshotNetMessage& snapshot = inboxA.back().message;
                const auto entryOf = [&snapshot](const Entity player) -> const NET::SnapshotEntry*
                {
                    for (const NET::SnapshotEntry& entry : snapshot.entries)
                    {
                        if (entry.serverEntity.index == player.index && entry.serverEntity.version == player.version) return &entry;
                    }
                    return nullptr;
                };
                const NET::SnapshotEntry* entryA = entryOf(EntityFromName(nameA));
                const NET::SnapshotEntry* entryB = entryOf(EntityFromName(nameB));
                Check("the snapshot lists A's and B's players by their server entities", entryA && entryB);
                Check("each player entry has kind Player",
                      entryA && entryB && entryA->kind == static_cast<std::uint8_t>(ReplicatedKind::Player) &&
                      entryB->kind == static_cast<std::uint8_t>(ReplicatedKind::Player));
                Check("A's entry sits at the spawn point, (0, 1, 5)",
                      entryA && entryA->position[0] == kPlayerSpawn.x && entryA->position[1] == kPlayerSpawn.y &&
                      entryA->position[2] == kPlayerSpawn.z);
                /* A default quaternion is the identity, w = 1 last on the wire */
                Check("A's entry carries the identity orientation, x y z w = 0 0 0 1",
                      entryA && entryA->orientation[0] == 0.0f && entryA->orientation[1] == 0.0f &&
                      entryA->orientation[2] == 0.0f && entryA->orientation[3] == 1.0f);
                Check("the snapshot's tick is a server tick, not 0",
                      snapshot.tick > 0 && snapshot.tick <= server->fixedTicks);
            }
            Check("neither client drops a snapshot",
                  clientA->Count("dropped a message") == 0 && clientB->Count("dropped a message") == 0);
            Check("two players fit in one packet, so the server prints no split warning",
                  server->Count("spans several packets") == 0);

            /* Copies are created through the command buffer, so they exist from the frame after the snapshot */
            Pump(library, {server.get(), clientA.get(), clientB.get()}, [] { return false; }, 5);
            for (Side* client : {clientA.get(), clientB.get()})
            {
                const char* who = client == clientA.get() ? "A" : "B";
                const std::uint32_t copies = CountMatching(client->world, COMPONENTS::MaskOf<ServerEntityComponent>());
                const auto& map = client->world.GetResources().Get<ServerEntityMap>();
                const Entity playerA = EntityFromName(nameA);
                const std::optional<Entity> copyOfA = map.Find(client->world, {.index = playerA.index, .version = playerA.version});
                const TransformComponent* transform = copyOfA ? client->world.GetComponent<TransformComponent>(*copyOfA) : nullptr;
                std::cout << "  client " << who << ":\n";
                Check("    holds one copy per server player, 2", copies == 2);
                Check("    its copy of A's player sits at the spawn point, scale 1",
                      transform && transform->position.x == kPlayerSpawn.x && transform->position.z == kPlayerSpawn.z &&
                      transform->scale.x == 1.0f);
            }
        }

        std::cout << "\nTEST CASE: A's input moves only A's player\n";
        {
            auto& connectionA = clientA->world.GetResources().Get<NET::ClientConnection>();
            Check("A sends Input { 1, MoveRight } unreliably",
                  connectionA.Send(NET::WriteNetMessage(NET::InputNetMessage{1, NET::kInputMoveRight}),
                                   NET::NetSendMode::Unreliable));
            /* Loopback almost never drops a packet, so a miss here means the input path is broken */
            const bool moved = Pump(library, {server.get(), clientA.get(), clientB.get()}, [&]
            {
                return server->Count("player " + nameA + " moves (1, 0)") == 1;
            });
            Check("the server logs A's player moving right", moved);
            Check("A's player's command points along +x", MoveXOf(serverWorld, nameA) == 1.0f);
            Check("B's player's command stays zero", MoveXOf(serverWorld, nameB) == 0.0f);
            Check("B's player logs no move", server->Count("player " + nameB + " moves") == 0);
            const InputTickComponent* inputTickA = serverWorld.GetComponent<InputTickComponent>(EntityFromName(nameA));
            Check("A's player records input tick 1 as applied", inputTickA && inputTickA->lastAppliedTick == 1);
            Check("the server sorted the input, so it dropped nothing", server->Count("dropped a message") == 0);
        }

        std::cout << "\nTEST CASE: A's aim fires a projectile that reaches both clients\n";
        {
            auto& connectionA = clientA->world.GetResources().Get<NET::ClientConnection>();
            const auto lastAppliedA = [&]
            {
                const InputTickComponent* inputTick = serverWorld.GetComponent<InputTickComponent>(EntityFromName(nameA));
                return inputTick ? inputTick->lastAppliedTick : 0u;
            };
            Check("B's player has a gun", serverWorld.GetComponent<GunComponent>(EntityFromName(nameB)) != nullptr);
            /* The move bit stays, so only the aim changes */
            Check("A sends Input { 2, MoveRight | AimUp }",
                  connectionA.Send(NET::WriteNetMessage(NET::InputNetMessage{2, NET::kInputMoveRight | NET::kInputAimUp}),
                                   NET::NetSendMode::Unreliable));
            std::uint64_t appliedTick = 0;
            const bool fired = Pump(library, {server.get(), clientA.get(), clientB.get()}, [&]
            {
                if (appliedTick == 0 && lastAppliedA() == 2) appliedTick = server->fixedTicks;
                return CountServerProjectiles(serverWorld) == 1;
            });
            const std::uint64_t firstReadyTick = ReadyTickOf(serverWorld, nameA);
            const std::uint64_t firedTick = firstReadyTick - kGunCooldownTicks;
            std::cout << "  input applied at server tick " << appliedTick << ", first shot at tick " << firedTick << "\n";
            Check("the server holds one projectile", fired);
            Check("A's gun fired within 2 ticks of the input",
                  fired && appliedTick > 0 && firedTick >= appliedTick && firedTick - appliedTick <= 2);
            Check("B's gun never fired: its ready tick stays 0", ReadyTickOf(serverWorld, nameB) == 0);

            const bool bothHold = Pump(library, {server.get(), clientA.get(), clientB.get()}, [&]
            {
                return CountHiddenProjectileReplicas(clientA->world) >= 1 &&
                    CountHiddenProjectileReplicas(clientB->world) >= 1;
            });
            Check("both clients hold a hidden projectile replica", bothHold);

            /* The server keeps the last command, so the aim stays held with no new input */
            const bool firedAgain = Pump(library, {server.get(), clientA.get(), clientB.get()}, [&]
            {
                return ReadyTickOf(serverWorld, nameA) != firstReadyTick;
            });
            Check("the held aim fires again", firedAgain);
            Check("the second shot comes 12 ticks after the first",
                  firedAgain && ReadyTickOf(serverWorld, nameA) - firstReadyTick == kGunCooldownTicks);
            Check("B's gun still never fired", ReadyTickOf(serverWorld, nameB) == 0);

            /* Clears the projectiles, so the leave cases below count only players */
            Check("A sends Input { 3, MoveRight }, which stops the aim",
                  connectionA.Send(NET::WriteNetMessage(NET::InputNetMessage{3, NET::kInputMoveRight}),
                                   NET::NetSendMode::Unreliable));
            const bool expired = Pump(library, {server.get(), clientA.get(), clientB.get()}, [&]
            {
                return CountServerProjectiles(serverWorld) == 0 && CountLiveReplicas(clientA->world) == 2 &&
                    CountLiveReplicas(clientB->world) == 2;
            });
            Check("every projectile expires, and both clients mark their replicas gone", expired);
            Check("the players and projectiles fit in one packet, so no split warning", server->Count("spans several packets") == 0);
        }

        std::cout << "\nTEST CASE: both ends of a connection report its stats\n";
        std::uint32_t serverHandleOfA = 0;
        {
            const OwningConnectionComponent* ownerA = serverWorld.GetComponent<OwningConnectionComponent>(EntityFromName(nameA));
            const ConnectionComponent* serverConnectionOfA =
                ownerA ? serverWorld.GetComponent<ConnectionComponent>(ownerA->connectionEntity) : nullptr;
            serverHandleOfA = serverConnectionOfA ? serverConnectionOfA->gnsConnectionHandle : 0;
            Check("the server knows A's connection handle", serverHandleOfA != 0);
            const auto& socket = serverWorld.GetResources().Get<NET::ServerSocket>();
            /* GNS reports delivery as -1 until it ends a 5 s window with packets in it, so A sends an input every
               frame, as a real client does. MoveRight keeps A's command as the last case left it */
            auto& clientEnd = clientA->world.GetResources().Get<NET::ClientConnection>();
            std::uint32_t inputTick = 4;
            const auto start = std::chrono::steady_clock::now();
            const bool measured = Pump(library, {server.get(), clientA.get(), clientB.get()}, [&]
            {
                clientEnd.Send(NET::WriteNetMessage(NET::InputNetMessage{inputTick++, NET::kInputMoveRight}),
                               NET::NetSendMode::Unreliable);
                const auto serverSide = socket.GetConnectionStats(serverHandleOfA);
                const auto clientSide = clientEnd.GetConnectionStats();
                return serverSide && clientSide && serverSide->pingMs >= 0 && clientSide->pingMs >= 0 &&
                    serverSide->deliveredLocal >= 0.0f && clientSide->deliveredLocal >= 0.0f &&
                    serverSide->outBytesPerSecond > 0.0f && clientSide->inBytesPerSecond > 0.0f;
            }, 1000);
            const auto waited = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
            const auto serverSide = socket.GetConnectionStats(serverHandleOfA);
            const auto clientSide = clientEnd.GetConnectionStats();
            std::cout << "  GNS filled every field after " << waited.count() << " ms\n";
            if (serverSide && clientSide)
            {
                std::cout << "  server end: ping " << serverSide->pingMs << " ms, delivered " << serverSide->deliveredLocal
                    << ", in " << serverSide->inBytesPerSecond << " B/s out " << serverSide->outBytesPerSecond << " B/s\n";
                std::cout << "  client end: ping " << clientSide->pingMs << " ms, delivered " << clientSide->deliveredLocal
                    << ", in " << clientSide->inBytesPerSecond << " B/s out " << clientSide->outBytesPerSecond << " B/s\n";
            }
            Check("both ends fill every field: ping at least 0, delivery known, bytes flowing", measured);
            Check("both ends report delivery between 0 and 1",
                  serverSide && clientSide && serverSide->deliveredLocal <= 1.0f && clientSide->deliveredLocal <= 1.0f &&
                  serverSide->deliveredLocal >= 0.0f && clientSide->deliveredLocal >= 0.0f);
            /* The server sends a snapshot every tick, so its out rate and the client's in rate are above 0 */
            Check("the server sends bytes and the client receives them",
                  serverSide && clientSide && serverSide->outBytesPerSecond > 0.0f && clientSide->inBytesPerSecond > 0.0f);
            Check("a handle GNS never gave out returns nothing", !socket.GetConnectionStats(0xFFFFFFF0u).has_value());

            /* GNS now knows the loss on both ends, so a little over a second gives each side its [Net] line */
            Pump(library, {server.get(), clientA.get(), clientB.get()}, [] { return false; }, 70);
            std::cout << "  client A: " << clientA->LastWordAfter("[Net] ping ") << " ms ping, server: "
                << server->LastWordAfter("[Net] all clients | out ") << " KB/s out in total\n";
            Check("client A prints a [Net] line with ping, loss 0.0%, and dropped old 0",
                  clientA->Count("[Net] ping ") >= 1 && clientA->Count("| loss in 0.0% |") >= 1 &&
                  clientA->Count("| dropped old 0\n") >= 1);
            const std::string connectionNameA = ownerA ? std::to_string(ownerA->connectionEntity.index) + ":" +
                std::to_string(ownerA->connectionEntity.version) : std::string("none");
            Check("the server prints a [Net] line for A's connection, with loss 0.0%",
                  server->Count("[Net] connection " + connectionNameA + " | ping ") >= 1 &&
                  server->Count("| loss in 0.0% |") >= 1);
            Check("the server prints the total out to every client", server->Count("[Net] all clients | out ") >= 1);
            Check("the server prints an [Input] line for A's player", server->Count("[Input] player " + nameA + " | missed ") >= 1);
        }

        std::cout << "\nTEST CASE: a client that never connects prints no [Net] line\n";
        {
            /* Nobody listens on this port, so the connection never reaches Connected */
            auto lonely = std::make_unique<Side>(Phase::Update);
            lonely->world.GetResources().Insert<NET::ClientConnection>("127.0.0.1:" + std::to_string(kPort + 1));
            lonely->world.GetResources().Insert<NET::MaxSnapshotTick>();
            lonely->systems.Add(Phase::Update, std::make_unique<ClientPrintConnectionStatsSystem>());
            /* 180 frames of 1/60 s is 3 s by the system's clock, three of its one-second windows */
            for (int frame = 0; frame < 180; ++frame) lonely->Run();
            Check("it printed nothing in three of its one-second windows", lonely->Count("[Net]") == 0);
        }

        std::cout << "\nTEST CASE: a client drops a message meant for the server\n";
        {
            const OwningConnectionComponent* ownerA = serverWorld.GetComponent<OwningConnectionComponent>(EntityFromName(nameA));
            const ConnectionComponent* connectionA =
                ownerA ? serverWorld.GetComponent<ConnectionComponent>(ownerA->connectionEntity) : nullptr;
            Check("A's player points at A's connection entity", connectionA != nullptr);
            if (connectionA)
            {
                const std::size_t dropsBeforeA = clientA->Count("dropped a message");
                const std::size_t dropsBeforeB = clientB->Count("dropped a message");
                auto& socket = serverWorld.GetResources().Get<NET::ServerSocket>();
                Check("the server sends an Input to A, which only a server reads",
                      socket.Send(connectionA->gnsConnectionHandle,
                                  NET::WriteNetMessage(NET::InputNetMessage{1, NET::kInputMoveRight}),
                                  NET::NetSendMode::Reliable));
                const bool dropped = Pump(library, {server.get(), clientA.get(), clientB.get()}, [&]
                {
                    return clientA->Count("dropped a message") == dropsBeforeA + 1;
                });
                Check("client A logs that it dropped the Input", dropped);
                Check("client B drops nothing", clientB->Count("dropped a message") == dropsBeforeB);
            }
        }

        std::cout << "\nTEST CASE: client A leaves\n";
        clientA.reset();
        const bool aGone = Pump(library, {server.get(), clientB.get()}, [&]
        {
            return CountConnections(serverWorld) == 1;
        });
        Check("the server drops to one connection and one player", aGone && CountPlayers(serverWorld) == 1);
        Check("A's player is gone from the server", !serverWorld.DoesEntityExist(EntityFromName(nameA)));
        Check("A's closed handle returns no stats",
              !serverWorld.GetResources().Get<NET::ServerSocket>().GetConnectionStats(serverHandleOfA).has_value());
        /* The apply only marks a gone replica. ClientDestroyGoneReplicasSystem destroys it later, in the delayed view */
        const bool copyGone = Pump(library, {server.get(), clientB.get()}, [&]
        {
            return CountLiveReplicas(clientB->world) == 1;
        });
        Check("client B marks its copy of A's player gone, leaving one live copy", copyGone);
        Check("the server logged one leave", server->Count(" left (") == 1);

        std::cout << "\nTEST CASE: client B leaves\n";
        clientB.reset();
        const bool bGone = Pump(library, {server.get()}, [&] { return CountConnections(serverWorld) == 0; });
        Check("the server drops to zero connections and zero players", bGone && CountPlayers(serverWorld) == 0);
        Check("the server logged two leaves", server->Count(" left (") == 2);

        std::cout << "\nTEST CASE: a Hello with the wrong protocol version is turned away\n";
        {
            /* A bare connection with no World, so the test chooses what it sends */
            NET::ClientConnection stranger("127.0.0.1:" + std::to_string(kPort));
            Check("the stranger connects", Pump(library, {server.get()}, [&] { return IsConnected(stranger); }));
            Check("the stranger's Hello with the next version is sent",
                  stranger.Send(NET::WriteNetMessage(NET::RequestConnectionNetMessage{NET::kProtocolVersion + 1}),
                                NET::NetSendMode::Reliable));
            const bool closed = Pump(library, {server.get()}, [&] { return !CloseReason(stranger).empty(); });
            Check("the server closes the stranger", closed);
            Check("the close says why: wrong protocol version",
                  CloseReason(stranger).find("wrong protocol version") != std::string::npos);
            Check("no player was spawned, and its connection entity is gone",
                  CountPlayers(serverWorld) == 0 && CountConnections(serverWorld) == 0);
        }

        std::cout << "\nTEST CASE: a second Hello from the same connection spawns no second player\n";
        {
            const std::size_t joinsBefore = server->Count("joined as player");
            const std::size_t dropsBefore = server->Count("dropped a message");
            NET::ClientConnection twice("127.0.0.1:" + std::to_string(kPort));
            Check("the client connects", Pump(library, {server.get()}, [&] { return IsConnected(twice); }));
            /* Both leave together, so they most likely land in one tick, before the tag lands at playback */
            const std::vector<std::byte> hello = NET::WriteNetMessage(NET::RequestConnectionNetMessage{NET::kProtocolVersion});
            Check("both Hellos are sent", twice.Send(hello, NET::NetSendMode::Reliable) &&
                                           twice.Send(hello, NET::NetSendMode::Reliable));
            const bool handled = Pump(library, {server.get()}, [&]
            {
                return server->Count("dropped a message") == dropsBefore + 1;
            });
            Check("the server drops the second Hello", handled);
            Check("it spawned one player", server->Count("joined as player") == joinsBefore + 1 &&
                  CountPlayers(serverWorld) == 1);
        }
        const bool twiceGone = Pump(library, {server.get()}, [&] { return CountConnections(serverWorld) == 0; });
        Check("when it closes, the server drops its connection and player", twiceGone && CountPlayers(serverWorld) == 0);

        std::cout << "\nTEST CASE: a third client is turned away while 2 are in\n";
        {
            const std::size_t joinsBefore = server->Count("joined as player");
            std::vector<std::unique_ptr<Side>> full;
            std::vector<Side*> sides{server.get()};
            for (std::uint32_t i = 0; i < kMaxPlayers; ++i)
            {
                full.push_back(MakeClient());
                sides.push_back(full.back().get());
            }
            const bool allIn = Pump(library, sides, [&]
            {
                return server->Count("joined as player") == joinsBefore + kMaxPlayers;
            });
            Check("the server spawns a player for each of the 2 clients", allIn);
            Check("the server holds 2 players", CountPlayers(serverWorld) == 2);

            NET::ClientConnection third("127.0.0.1:" + std::to_string(kPort));
            const bool refused = Pump(library, sides, [&] { return !CloseReason(third).empty(); });
            Check("the third client is closed", refused);
            Check("the close says why: Server full", CloseReason(third).find("Server full") != std::string::npos);
            Check("the server logged turning it away", server->Count("turned a client away: full") == 1);
            Check("the server still holds 2 connections and 2 players",
                  CountConnections(serverWorld) == 2 && CountPlayers(serverWorld) == 2);

            full.clear();
            const bool empty = Pump(library, {server.get()}, [&] { return CountConnections(serverWorld) == 0; });
            Check("both leave, and the server drops to zero", empty && CountPlayers(serverWorld) == 0);
        }

        std::cout << "\nTEST CASE: ServerApplyInputSystem drops old and repeated inputs, with no GNS\n";
        {
            /* The test fills the inbox itself, so every tick sees the exact order it sets */
            Side side(Phase::Fixed);
            World& world = side.world;
            auto& [entries] = world.GetResources().Insert<NET::NetMessageInbox<NET::InputNetMessage>>();
            side.systems.Add(Phase::Fixed, std::make_unique<ServerApplyInputSystem>(world));

            const Entity connection = world.CreateEntity(ConnectionComponent{.gnsConnectionHandle = 1});
            const Entity stranger = world.CreateEntity(ConnectionComponent{.gnsConnectionHandle = 2});
            const Entity player = world.CreateEntity(PlayerCommandComponent{},
                                                     OwningConnectionComponent{.connectionEntity = connection},
                                                     InputTickComponent{});
            const auto tick = [&](const std::initializer_list<NET::InputNetMessage> messages, const Entity from)
            {
                entries.clear();
                for (const NET::InputNetMessage& message : messages) entries.push_back({ToBits(from), 1, message});
                side.Run();
            };
            const auto moveX = [&] { return world.GetComponent<PlayerCommandComponent>(player)->moveDirection.x; };
            const auto moveZ = [&] { return world.GetComponent<PlayerCommandComponent>(player)->moveDirection.z; };
            const auto lastApplied = [&] { return world.GetComponent<InputTickComponent>(player)->lastAppliedTick; };
            const auto missed = [&] { return world.GetComponent<InputTickComponent>(player)->missedTicks; };
            const auto longestRun = [&] { return world.GetComponent<InputTickComponent>(player)->longestMissRun; };

            tick({{5, NET::kInputMoveRight}}, connection);
            Check("tick 5 applies: the command points along +x", moveX() == 1.0f && lastApplied() == 5);
            Check("the first input after spawn counts no missed ticks", missed() == 0 && longestRun() == 0);

            tick({{3, NET::kInputMoveLeft}}, connection);
            Check("3 after 5 is dropped: the command stays +x", moveX() == 1.0f && lastApplied() == 5);

            tick({{5, NET::kInputMoveLeft}}, connection);
            Check("5 again is dropped as a repeat", moveX() == 1.0f && lastApplied() == 5);

            const std::size_t movesBefore = side.Count(" moves (");
            tick({{6, NET::kInputMoveUp}, {6, NET::kInputMoveUp}}, connection);
            Check("6 twice in one tick applies once", moveZ() == -1.0f && lastApplied() == 6 &&
                  side.Count(" moves (") == movesBefore + 1);
            Check("5 then 6 counts no missed ticks, though 3 and a repeat 5 came between", missed() == 0);

            /* The newer one comes first, so the system must pick the highest, not the last */
            tick({{8, NET::kInputMoveLeft}, {7, NET::kInputMoveDown}}, connection);
            Check("8 and 7 in one tick apply 8, the newest", moveX() == -1.0f && moveZ() == 0.0f && lastApplied() == 8);
            Check("7, bunched into the same tick as 8, counts as 1 missed tick", missed() == 1 && longestRun() == 1);

            tick({{100, NET::kInputMoveRight}}, stranger);
            Check("an input from a connection with no player writes nothing", moveX() == -1.0f && lastApplied() == 8);

            tick({}, connection);
            Check("a tick with no input keeps the last command", moveX() == -1.0f && lastApplied() == 8);

            const std::size_t movesBeforeSame = side.Count(" moves (");
            tick({{9, NET::kInputMoveLeft}}, connection);
            Check("a newer input with the same direction applies, and logs no move",
                  lastApplied() == 9 && side.Count(" moves (") == movesBeforeSame);

            /* The [Input] line resets both counts each second; the test resets them by hand */
            world.GetComponent<InputTickComponent>(player)->missedTicks = 0;
            world.GetComponent<InputTickComponent>(player)->longestMissRun = 0;
            tick({{12, NET::kInputMoveLeft}}, connection);
            Check("9 then 12 counts 2 missed ticks, in a run of 2", missed() == 2 && longestRun() == 2);
            tick({{14, NET::kInputMoveLeft}}, connection);
            Check("12 then 14 adds 1 missed tick, and the longest run stays 2", missed() == 3 && longestRun() == 2);

            /* The client's tick wraps from 0xFFFFFFFF to 0 after about 2.3 years at 60 Hz */
            world.GetComponent<InputTickComponent>(player)->missedTicks = 0;
            world.GetComponent<InputTickComponent>(player)->longestMissRun = 0;
            world.GetComponent<InputTickComponent>(player)->lastAppliedTick = 0xFFFFFFFEu;
            tick({{0xFFFFFFFFu, NET::kInputMoveRight}}, connection);
            Check("tick 0xFFFFFFFF after 0xFFFFFFFE applies", moveX() == 1.0f && lastApplied() == 0xFFFFFFFFu);
            tick({{1, NET::kInputMoveLeft}, {0xFFFFFFFEu, NET::kInputMoveUp}}, connection);
            Check("tick 1 after 0xFFFFFFFF applies across the wrap, and the old 0xFFFFFFFE in the same tick loses",
                  moveX() == -1.0f && moveZ() == 0.0f && lastApplied() == 1);
            Check("the gap across the wrap counts 1 missed tick, tick 0", missed() == 1 && longestRun() == 1);
        }
    }
    catch (const std::exception& error)
    {
        ++checks;
        ++failures;
        std::cout << "  FAIL  threw: " << error.what() << "\n";
    }

    std::cout << "\n" << (failures == 0 ? Pass : Fail) << checks - failures << " of " << checks
        << " checks passed" << Reset << "\n";
    return failures == 0 ? 0 : 1;
}

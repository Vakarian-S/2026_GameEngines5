/*
 * Tests for the client side of replication: ServerEntityMap now, and IsNewerTick and
 * ClientApplySnapshotSystem as E5 adds them. Also FollowCameraSystem, which follows a replica on a client and the
 * local player offline. Built as their own program.
 *
 * They use the ECS and the net messages but no GNS.
 * EcsTests stays about the ECS itself.
 *
 * One program, one test: it counts its own checks and returns non zero if any of them fail.
 */

#include <cmath>
#include <initializer_list>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "MMath.h"
#include "Vector.h"
#include "app/NetworkArguments.h"
#include "core/Camera.h"
#include "core/Components.h"
#include "core/time/FixedStep.h"
#include "ecs/CommandBuffer.h"
#include "ecs/Entity.h"
#include "ecs/Phase.h"
#include "ecs/Query.h"
#include "ecs/SystemRegistry.h"
#include "ecs/World.h"
#include "game/Components.h"
#include "game/KindVisualTable.h"
#include "game/ClientReplicationStats.h"
#include "game/ReplicationComponents.h"
#include "game/ServerEntityMap.h"
#include "game/ServerTransformHistory.h"
#include "game/systems/FollowCameraSystem.h"
#include "game/systems/netcode/client/ClientAdvanceInterpolationClockSystem.h"
#include "game/systems/netcode/client/ClientApplySnapshotSystem.h"
#include "game/systems/netcode/client/ClientDestroyGoneReplicasSystem.h"
#include "game/systems/netcode/client/ClientInterpolateReplicasSystem.h"
#include "game/systems/netcode/client/ClientShowSpawnedReplicasSystem.h"
#include "game/systems/netcode/client/ClientTagLocalPlayerSystem.h"
#include "net/LocalPlayerServerEntity.h"
#include "net/NetMessageInbox.h"
#include "net/NetMessages.h"
#include "net/ServerEntity.h"
#include "net/SnapshotInterpolationClock.h"
#include "net/Tick.h"

namespace
{
    int checks = 0;
    int failures = 0;

    constexpr const char* Pass = "\x1b[1;32m";
    constexpr const char* Fail = "\x1b[1;91m";
    constexpr const char* Reset = "\x1b[0m";

    /** Prints one named expectation, and remembers whether it held. */
    void Check(const char* what, const bool held)
    {
        ++checks;
        if (!held) ++failures;
        std::cout << (held ? "  pass  " : "  FAIL  ") << what << "\n";
    }

    /** A component for the test's local copies. The map never reads it; a copy only needs to exist */
    struct CopyMarkerComponent
    {
        int value;
    };

    /** @return true when found holds exactly expected */
    bool Is(const std::optional<Entity>& found, const Entity expected)
    {
        return found && found->index == expected.index && found->version == expected.version;
    }

    /** @return true when a and b differ by less than a rounding error */
    bool Near(const float a, const float b)
    {
        return std::fabs(a - b) < 1e-5f;
    }

    /** The scale the test's visual table gives a projectile, so a check can tell the kinds apart */
    constexpr float kTestProjectileScale = 0.3f;

    /** A client World as BossFightScene builds one, with the apply and tag systems and their resources, and no GNS */
    struct Client
    {
        World world{WorldConfig{64, 64 * 1024}};
        SystemRegistry systems{world};
        /** What the client's systems printed */
        std::ostringstream log;

        /**
         * @param withClock also adds the clock, interpolate, show and destroy systems after the apply, in
         * BossFightScene's order. Off, the apply runs alone, so its cases see the replicas as it left them
         */
        explicit Client(const bool withClock = false)
        {
            world.GetResources().Insert<NET::NetMessageInbox<NET::SnapshotNetMessage>>();
            world.GetResources().Insert<ServerEntityMap>();
            world.GetResources().Insert<NET::MaxSnapshotTick>();
            world.GetResources().Insert<NET::LocalPlayerServerEntity>();
            world.GetResources().Insert<KindVisualTable>(KindVisualTable{.visuals = {{
                {.renderable = {}, .scale = 1.0f},
                {.renderable = {}, .scale = 3.0f},
                {.renderable = {}, .scale = kTestProjectileScale},
            }}});
            systems.Add(Phase::Update, std::make_unique<ClientApplySnapshotSystem>(world));
            systems.Add(Phase::Update, std::make_unique<ClientTagLocalPlayerSystem>());
            if (!withClock) return;
            world.GetResources().Insert<NET::SnapshotInterpolationClock>();
            world.GetResources().Insert<ClientReplicationStats>();
            world.GetResources().Insert<NET::SnapshotInterpolationEnabled>();
            systems.Add(Phase::Update, std::make_unique<ClientAdvanceInterpolationClockSystem>());
            systems.Add(Phase::Update, std::make_unique<ClientInterpolateReplicasSystem>(world));
            systems.Add(Phase::Update, std::make_unique<ClientShowSpawnedReplicasSystem>(world));
            systems.Add(Phase::Update, std::make_unique<ClientDestroyGoneReplicasSystem>(world));
        }

        /** @return the client's interpolation clock. Only a client built withClock has one */
        const NET::SnapshotInterpolationClock& Clock()
        {
            return world.GetResources().Get<NET::SnapshotInterpolationClock>();
        }

        /** Switches snapshot interpolation, as Application does from Ctrl+I. Only a client built withClock has it */
        void SetSnapshotInterpolation(const bool on)
        {
            world.GetResources().Set<NET::SnapshotInterpolationEnabled>({.on = on});
        }

        /** @return this second's stats so far. Only a client built withClock has them */
        const ClientReplicationStats& Stats()
        {
            return world.GetResources().Get<ClientReplicationStats>();
        }

        /** Puts the snapshots in the inbox, as the sorter would in one frame, and runs Update with its playback */
        void Frame(const std::initializer_list<NET::SnapshotNetMessage> snapshots)
        {
            auto& [entries] = world.GetResources().Get<NET::NetMessageInbox<NET::SnapshotNetMessage>>();
            entries.clear();
            for (const NET::SnapshotNetMessage& snapshot : snapshots) entries.push_back({0, 0, snapshot});
            std::streambuf* console = std::cout.rdbuf(log.rdbuf());
            systems.RunPhase(Phase::Update, 1.0f / 60.0f);
            std::cout.rdbuf(console);
        }

        /** Stores which server entity is this client's player, as ClientReceiveNetMessagesSystem does on a Welcome */
        void Welcome(const NET::ServerEntity player)
        {
            world.GetResources().Set<NET::LocalPlayerServerEntity>({.serverEntity = player});
        }

        /** @return true when the client has a copy of the server entity and it holds LocalPlayerTag */
        bool IsTagged(const NET::ServerEntity serverEntity)
        {
            const std::optional<Entity> copy = CopyOf(serverEntity);
            return copy && world.HasComponent<LocalPlayerTag>(*copy);
        }

        /** @return how many entities hold LocalPlayerTag */
        std::uint32_t TagCount()
        {
            Query query(world, COMPONENTS::MaskOf<LocalPlayerTag>());
            return query.Count();
        }

        /** @return how many copies of server entities this World holds */
        std::uint32_t CopyCount()
        {
            Query query(world, COMPONENTS::MaskOf<ServerEntityComponent>());
            return query.Count();
        }

        /** @return the local copy of a server entity, or nothing when the client has none */
        std::optional<Entity> CopyOf(const NET::ServerEntity serverEntity)
        {
            return world.GetResources().Get<ServerEntityMap>().Find(world, serverEntity);
        }

        /** @return the copy's transform, or null when the client has no copy */
        const TransformComponent* TransformOf(const NET::ServerEntity serverEntity)
        {
            const std::optional<Entity> copy = CopyOf(serverEntity);
            return copy ? world.GetComponent<TransformComponent>(*copy) : nullptr;
        }

        /** @return the client's record of the highest server tick received and the dropped snapshots */
        const NET::MaxSnapshotTick& MaxTick()
        {
            return world.GetResources().Get<NET::MaxSnapshotTick>();
        }

        /** @return how many replicas are not marked gone */
        std::uint32_t LiveCount()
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

        /** @return the replica's ServerEntityComponent, or null when the client has no replica in the map */
        const ServerEntityComponent* IdOf(const NET::ServerEntity serverEntity)
        {
            const std::optional<Entity> copy = CopyOf(serverEntity);
            return copy ? world.GetComponent<ServerEntityComponent>(*copy) : nullptr;
        }

        /** @return the replica's sample for a server tick, or null when its history does not hold that tick */
        const ServerTransformSample* SampleOf(const NET::ServerEntity serverEntity, const std::uint32_t serverTick)
        {
            const std::optional<Entity> copy = CopyOf(serverEntity);
            const ServerTransformHistoryComponent* history =
                copy ? world.GetComponent<ServerTransformHistoryComponent>(*copy) : nullptr;
            if (!history) return nullptr;
            const ServerTransformSample& sample = history->samples[ServerTransformHistorySlot(serverTick)];
            return sample.serverTick == serverTick ? &sample : nullptr;
        }

        /** @return the replica's PendingSpawnComponent, or null when it has none */
        const PendingSpawnComponent* PendingOf(const NET::ServerEntity serverEntity)
        {
            const std::optional<Entity> copy = CopyOf(serverEntity);
            return copy ? world.GetComponent<PendingSpawnComponent>(*copy) : nullptr;
        }

        /** @return how many times text appears in this client's log */
        [[nodiscard]] std::size_t Count(const std::string& text) const
        {
            const std::string all = log.str();
            std::size_t count = 0;
            for (std::size_t at = all.find(text); at != std::string::npos; at = all.find(text, at + text.size())) ++count;
            return count;
        }
    };

    /** @return a snapshot entry at a position, facing along the identity orientation */
    NET::SnapshotEntry EntryAt(const NET::ServerEntity serverEntity, const ReplicatedKind kind, const float x, const float y,
                               const float z)
    {
        return {.serverEntity = serverEntity, .kind = static_cast<std::uint8_t>(kind), .position = {x, y, z},
                .orientation = {0.0f, 0.0f, 0.0f, 1.0f}};
    }

    /** A World with a camera, one player and FollowCameraSystem */
    struct CameraRun
    {
        World world{WorldConfig{64, 64 * 1024}};
        SystemRegistry systems{world};
        Entity player{};

        /** @param online true gives the player no PreviousStepTransformComponent, as a client's replica has none */
        CameraRun(const bool online, const MATH::Vec3& position)
        {
            world.GetResources().Insert<Camera>();
            world.GetResources().Insert<FixedStepAlpha>(FixedStepAlpha{.alpha = 0.0f});
            systems.Add(Phase::Update, std::make_unique<FollowCameraSystem>(world));
            const TransformComponent transform{.position = position};
            player = online
                         ? world.CreateEntity(transform, LocalPlayerTag{})
                         : world.CreateEntity(transform, PreviousStepTransformComponent{transform}, LocalPlayerTag{});
        }

        /** Puts the player at a position with no motion between its last two steps */
        void MovePlayer(const MATH::Vec3& position)
        {
            world.GetComponent<TransformComponent>(player)->position = position;
            if (auto* previous = world.GetComponent<PreviousStepTransformComponent>(player))
                previous->transform.position = position;
        }

        /** Runs Update once. @return where the camera is after it */
        MATH::Vec3 Frame(const float seconds, const float alpha = 0.0f)
        {
            world.GetResources().Set<FixedStepAlpha>({.alpha = alpha});
            systems.RunPhase(Phase::Update, seconds);
            const MATH::Matrix4 cameraToWorld = MATH::MMath::inverse(world.GetResources().Get<Camera>().view);
            return {cameraToWorld[12], cameraToWorld[13], cameraToWorld[14]};
        }
    };

    /** @return true when a and b differ by less than a millimetre on every axis. The camera goes through an inverse */
    bool NearPoint(const MATH::Vec3& a, const MATH::Vec3& b)
    {
        return std::fabs(a.x - b.x) < 1e-3f && std::fabs(a.y - b.y) < 1e-3f && std::fabs(a.z - b.z) < 1e-3f;
    }

    /** What ReadNetworkSettings gave for a command line: the settings, or the text of the error it threw */
    struct ParsedArguments
    {
        std::optional<NetworkSettings> settings;
        std::string error;
    };

    /** Runs ReadNetworkSettings on words, as main gets them after the program's name */
    ParsedArguments ParseArguments(const std::initializer_list<const char*> words)
    {
        std::vector<std::string> storage{"GameEngines5"};
        for (const char* word : words) storage.emplace_back(word);
        std::vector<char*> argv;
        for (std::string& word : storage) argv.push_back(word.data());
        try
        {
            return {.settings = ReadNetworkSettings(static_cast<int>(argv.size()), argv.data())};
        }
        catch (const std::invalid_argument& error)
        {
            return {.error = error.what()};
        }
    }

    /** @return true when ReadNetworkSettings throws on words */
    bool Rejects(const std::initializer_list<const char*> words)
    {
        const ParsedArguments parsed = ParseArguments(words);
        return !parsed.settings && !parsed.error.empty();
    }

    /** @return a number in [0, 1) that depends only on n, so a schedule built from it repeats on every run */
    float Noise(std::uint32_t n)
    {
        n *= 2654435761u;
        n ^= n >> 16;
        n *= 2246822519u;
        n ^= n >> 13;
        return static_cast<float>(n & 0xFFFFFFu) / 16777216.0f;
    }

    /**
     * Runs the interpolation clock the way ClientAdvanceInterpolationClockSystem does, against a server that sends one
     * snapshot per tick. Server tick base + n leaves at n / 60 s and arrives latency(n) seconds later, or never
     * when lost(n). Each frame raises the max to the newest arrived tick, then advances the clock
     */
    struct ClockRun
    {
        NET::SnapshotInterpolationClock clock{};
        NET::MaxSnapshotTick max{};
        std::uint32_t base = 0;
        float frameSeconds = 1.0f / 60.0f;
        float (*latency)(std::uint32_t) = [](std::uint32_t) { return 0.0f; };
        bool (*lost)(std::uint32_t) = [](std::uint32_t) { return false; };

        std::uint32_t frame = 0;
        float rateMin = 10.0f;
        float rateMax = 0.0f;
        std::uint32_t resets = 0;
        bool wentBackward = false;
        /** Frames where the drawing caught up with the newest tick, so no sample lay ahead to interpolate toward */
        std::uint32_t starved = 0;

        /** @return the clock's delay behind the newest tick, in server ticks */
        [[nodiscard]] float Delay() const
        {
            return static_cast<float>(static_cast<std::int32_t>(max.maxServerTick - clock.interpolatedTick)) -
                clock.fraction;
        }

        /** Runs one frame. @return the error the clock measured, when a newer tick arrived this frame */
        std::optional<float> Step()
        {
            ++frame;
            const float now = static_cast<float>(frame) * frameSeconds;
            /* Server ticks sent by now, newest first: the first one that arrived and beats the max wins */
            for (auto n = static_cast<std::uint32_t>(now * 60.0f); n >= 1; --n)
            {
                if (!NET::IsNewerTick(base + n, max.maxServerTick)) break;
                if (lost(n) || static_cast<float>(n) / 60.0f + latency(n) > now) continue;
                max.maxServerTick = base + n;
                break;
            }

            std::optional<float> measured;
            if (clock.started && max.maxServerTick != clock.lastCheckedServerTick)
            {
                measured = Delay() - static_cast<float>(NET::kInterpolationDelayTicks);
            }
            const std::uint32_t tickBefore = clock.interpolatedTick;
            const float fractionBefore = clock.fraction;
            const bool wasStarted = clock.started;

            const NET::InterpolationClockStep step =
                NET::AdvanceInterpolationTick(clock, max, frameSeconds * 60.0f);
            rateMin = std::fmin(rateMin, step.rate);
            rateMax = std::fmax(rateMax, step.rate);
            if (step.reset) ++resets;
            if (wasStarted && !step.reset)
            {
                const float moved = static_cast<float>(static_cast<std::int32_t>(clock.interpolatedTick - tickBefore)) +
                    clock.fraction - fractionBefore;
                if (moved < -1e-4f) wentBackward = true;
            }
            if (clock.started && Delay() <= 0.0f) ++starved;
            return measured;
        }

        /** Runs the frames that fit in the given seconds */
        void Run(const float seconds)
        {
            const auto frames = static_cast<std::uint32_t>(seconds / frameSeconds);
            for (std::uint32_t i = 0; i < frames; ++i) Step();
        }

        /** Forgets the rates seen so far, so a check can look at a later stretch alone */
        void ForgetRates()
        {
            rateMin = 10.0f;
            rateMax = 0.0f;
        }
    };

    /** The orientation that turns nothing */
    const MATH::Quaternion kIdentity(1.0f, MATH::Vec3(0.0f, 0.0f, 0.0f));

    /** @return a history with one sample per server tick, each at its x on the x axis, facing the identity */
    ServerTransformHistoryComponent HistoryAlongX(
        const std::initializer_list<std::pair<std::uint32_t, float>> ticksAndX)
    {
        ServerTransformHistoryComponent history{};
        for (const auto& [serverTick, x] : ticksAndX)
        {
            WriteServerTransformHistorySample(history, serverTick, MATH::Vec3(x, 0.0f, 0.0f), kIdentity);
        }
        return history;
    }
}

int main()
{
    std::cout << "ReplicationTests\n\n";

    std::cout << "TEST CASE: IsNewerTick orders ticks, also across the u32 wrap\n";
    {
        Check("2 is newer than 1", NET::IsNewerTick(2, 1));
        Check("1 is not newer than 2", !NET::IsNewerTick(1, 2));
        Check("1 is not newer than 1: equal never counts", !NET::IsNewerTick(1, 1));
        Check("1 is newer than 0, the 'none yet' value", NET::IsNewerTick(1, 0));
        Check("0 is newer than 0xFFFFFFFF, across the wrap", NET::IsNewerTick(0, 0xFFFFFFFFu));
        Check("0xFFFFFFFF is not newer than 0, across the wrap", !NET::IsNewerTick(0xFFFFFFFFu, 0));
        Check("5 is newer than 0xFFFFFFFA, six ticks across the wrap", NET::IsNewerTick(5, 0xFFFFFFFAu));
    }

    std::cout << "\nTEST CASE: ServerEntityMap finds a copy by server index and version\n";
    {
        World world{WorldConfig{64, 64 * 1024}};
        ServerEntityMap map;

        Check("an empty map finds nothing", !map.Find(world, {.index = 0, .version = 1}));
        map.Remove({.index = 5, .version = 1});
        Check("Remove on an empty map does nothing", !map.Find(world, {.index = 5, .version = 1}));

        const Entity copyA = world.CreateEntity(CopyMarkerComponent{1});
        map.Insert({.index = 0, .version = 1}, copyA);
        Check("an inserted copy is found by its server entity", Is(map.Find(world, {.index = 0, .version = 1}), copyA));
        Check("the same index with another version is not found", !map.Find(world, {.index = 0, .version = 2}));
        Check("an index past the end is not found", !map.Find(world, {.index = 1, .version = 1}));

        const Entity copyB = world.CreateEntity(CopyMarkerComponent{2});
        map.Insert({.index = 200, .version = 3}, copyB);
        Check("an index past the array's size grows it, and is found", Is(map.Find(world, {.index = 200, .version = 3}), copyB));
        Check("growing keeps the earlier copy", Is(map.Find(world, {.index = 0, .version = 1}), copyA));
        Check("a gap slot inside the grown array finds nothing", !map.Find(world, {.index = 100, .version = 1}));
        Check("version 0 never matches an empty slot", !map.Find(world, {.index = 100, .version = 0}));
    }

    std::cout << "\nTEST CASE: Remove clears a slot only when the versions match\n";
    {
        World world{WorldConfig{64, 64 * 1024}};
        ServerEntityMap map;
        const Entity oldCopy = world.CreateEntity(CopyMarkerComponent{1});
        map.Insert({.index = 7, .version = 1}, oldCopy);

        /* The server freed index 7 and reused it: the new copy takes the slot before the old one is removed */
        const Entity newCopy = world.CreateEntity(CopyMarkerComponent{2});
        map.Insert({.index = 7, .version = 2}, newCopy);
        map.Remove({.index = 7, .version = 1});
        Check("Remove with the old version keeps the new copy's slot", Is(map.Find(world, {.index = 7, .version = 2}), newCopy));

        map.Remove({.index = 7, .version = 2});
        Check("Remove with the matching version clears the slot", !map.Find(world, {.index = 7, .version = 2}));
        map.Remove({.index = 500, .version = 1});
        Check("Remove past the end does nothing", !map.Find(world, {.index = 500, .version = 1}));
    }

    std::cout << "\nTEST CASE: Find treats a dead local copy as not found\n";
    {
        World world{WorldConfig{64, 64 * 1024}};
        ServerEntityMap map;
        const Entity copy = world.CreateEntity(CopyMarkerComponent{1});
        map.Insert({.index = 3, .version = 1}, copy);
        world.DestroyEntity(copy);
        Check("a destroyed copy is not found, though the slot still matches", !map.Find(world, {.index = 3, .version = 1}));

        /* A reserved handle is not alive until playback, so Find misses it until then */
        CommandBuffer commands(world);
        const Entity reserved = commands.CreateEntity(CopyMarkerComponent{2});
        map.Insert({.index = 4, .version = 1}, reserved);
        Check("a copy reserved in the command buffer is not found before playback", !map.Find(world, {.index = 4, .version = 1}));
        commands.Playback();
        Check("the same copy is found after playback", Is(map.Find(world, {.index = 4, .version = 1}), reserved));
    }

    constexpr NET::ServerEntity kPlayer{.index = 1, .version = 1};
    constexpr NET::ServerEntity kBoss{.index = 2, .version = 1};

    std::cout << "\nTEST CASE: ClientApplySnapshotSystem creates a hidden replica per entry, with its kind's scale\n";
    {
        Client client;
        Check("a frame with an empty inbox creates nothing", (client.Frame({}), client.CopyCount() == 0));

        NET::SnapshotEntry boss = EntryAt(kBoss, ReplicatedKind::Boss, 0.0f, 0.0f, -4.0f);
        /* A quarter turn about y: x y z w = 0, sin 45, 0, cos 45 */
        boss.orientation = {0.0f, 0.70710678f, 0.0f, 0.70710678f};
        client.Frame({{.tick = 1, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 1.0f, 2.0f, 3.0f), boss}}});
        Check("the first snapshot creates two replicas", client.CopyCount() == 2);

        const TransformComponent* player = client.TransformOf(kPlayer);
        Check("the player replica starts at the entry's position, (1, 2, 3)",
              player && player->position.x == 1.0f && player->position.y == 2.0f && player->position.z == 3.0f);
        Check("the player replica has the Player scale, 1", player && player->scale.x == 1.0f && player->scale.z == 1.0f);
        const TransformComponent* bossCopy = client.TransformOf(kBoss);
        Check("the boss replica has the Boss scale on all three axes, 3",
              bossCopy && bossCopy->scale.x == 3.0f && bossCopy->scale.y == 3.0f && bossCopy->scale.z == 3.0f);
        Check("the boss replica's orientation lands x y z w as i j k w",
              bossCopy && Near(bossCopy->orientation.i, 0.0f) && Near(bossCopy->orientation.j, 0.70710678f) &&
              Near(bossCopy->orientation.k, 0.0f) && Near(bossCopy->orientation.w, 0.70710678f));

        const ServerEntityComponent* id = client.IdOf(kPlayer);
        Check("the replica records its server entity, lastSeenTick 1 and goneTick 0",
              id && id->serverEntity.index == 1 && id->serverEntity.version == 1 && id->lastSeenTick == 1 &&
              id->goneTick == 0);
        const ServerTransformSample* sample = client.SampleOf(kPlayer, 1);
        Check("its history holds tick 1's sample at (1, 2, 3)",
              sample && sample->position.x == 1.0f && sample->position.y == 2.0f && sample->position.z == 3.0f);

        const PendingSpawnComponent* pending = client.PendingOf(kBoss);
        Check("the replica waits hidden: PendingSpawnComponent with firstServerTick 1 and the Boss kind",
              pending && pending->firstServerTick == 1 && pending->kind == ReplicatedKind::Boss);
        const std::optional<Entity> bossEntity = client.CopyOf(kBoss);
        Check("it has no RenderableComponent until it is shown",
              bossEntity && !client.world.GetComponent<RenderableComponent>(*bossEntity));
    }

    std::cout << "\nTEST CASE: ClientApplySnapshotSystem writes later snapshots into the history, not the transform\n";
    {
        Client client;
        client.Frame({{.tick = 1, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 1.0f, 2.0f, 3.0f)}}});
        const std::optional<Entity> before = client.CopyOf(kPlayer);

        client.Frame({{.tick = 2, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 4.0f, 5.0f, 6.0f)}}});
        const ServerTransformSample* second = client.SampleOf(kPlayer, 2);
        Check("tick 2's sample sits at (4, 5, 6)",
              second && second->position.x == 4.0f && second->position.y == 5.0f && second->position.z == 6.0f);
        Check("tick 1's sample stays in its own slot", client.SampleOf(kPlayer, 1) != nullptr);
        const TransformComponent* player = client.TransformOf(kPlayer);
        Check("the transform stays at the first sample: only snapshot interpolation moves a replica",
              player && player->position.x == 1.0f);
        Check("the same local entity, and no new replica",
              before && Is(client.CopyOf(kPlayer), *before) && client.CopyCount() == 1);
        Check("lastSeenTick rises to 2", client.IdOf(kPlayer) && client.IdOf(kPlayer)->lastSeenTick == 2);
    }

    std::cout << "\nTEST CASE: ClientApplySnapshotSystem marks unlisted replicas gone instead of destroying them\n";
    {
        Client client;
        client.Frame({{.tick = 1, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 0.0f, 0.0f, 0.0f),
                                              EntryAt(kBoss, ReplicatedKind::Boss, 0.0f, 0.0f, 0.0f)}}});
        const std::optional<Entity> bossEntity = client.CopyOf(kBoss);
        const std::optional<Entity> playerEntity = client.CopyOf(kPlayer);

        client.Frame({{.tick = 3, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 0.0f, 0.0f, 0.0f)}}});
        const ServerEntityComponent* bossId =
            bossEntity ? client.world.GetComponent<ServerEntityComponent>(*bossEntity) : nullptr;
        Check("a snapshot without the boss keeps its entity alive", bossEntity && client.world.DoesEntityExist(*bossEntity));
        Check("the boss is marked with goneTick 3, the snapshot that dropped it", bossId && bossId->goneTick == 3);
        Check("the boss leaves the map", !client.CopyOf(kBoss));
        Check("the player stays alive, in the map, with goneTick 0",
              client.IdOf(kPlayer) && client.IdOf(kPlayer)->goneTick == 0 && client.LiveCount() == 1);

        client.Frame({});
        Check("a frame with no snapshot marks nothing", client.LiveCount() == 1 && client.CopyCount() == 2);

        client.Frame({{.tick = 4, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 0.0f, 0.0f, 0.0f)}}});
        Check("a later snapshot leaves the boss's goneTick at 3", bossId && bossId->goneTick == 3);

        client.Frame({{.tick = 5, .entries = {}}});
        const ServerEntityComponent* playerId =
            playerEntity ? client.world.GetComponent<ServerEntityComponent>(*playerEntity) : nullptr;
        Check("an empty snapshot marks every live replica gone", client.LiveCount() == 0 && playerId &&
              playerId->goneTick == 5);
        Check("both entities still exist, for ClientDestroyGoneReplicasSystem", client.CopyCount() == 2);
    }

    std::cout << "\nTEST CASE: ClientApplySnapshotSystem gives a reused server index its own replica\n";
    {
        Client client;
        client.Frame({{.tick = 1, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 0.0f, 0.0f, 0.0f)}}});
        const std::optional<Entity> oldCopy = client.CopyOf(kPlayer);

        /* The server freed index 1 and gave it to a projectile, version 2, between two snapshots */
        constexpr NET::ServerEntity reused{.index = 1, .version = 2};
        client.Frame({{.tick = 2, .entries = {EntryAt(reused, ReplicatedKind::Projectile, 7.0f, 0.0f, 0.0f)}}});
        const ServerEntityComponent* oldId = oldCopy ? client.world.GetComponent<ServerEntityComponent>(*oldCopy) : nullptr;
        Check("the old replica is marked gone at tick 2, and still exists",
              oldId && oldId->goneTick == 2 && client.world.DoesEntityExist(*oldCopy));
        const TransformComponent* projectile = client.TransformOf(reused);
        Check("the new replica is found by version 2, with the Projectile scale",
              projectile && projectile->scale.x == kTestProjectileScale && projectile->position.x == 7.0f);
        Check("one live replica of two", client.LiveCount() == 1 && client.CopyCount() == 2);

        client.Frame({{.tick = 3, .entries = {EntryAt(reused, ReplicatedKind::Projectile, 8.0f, 0.0f, 0.0f)}}});
        const ServerTransformSample* sample = client.SampleOf(reused, 3);
        Check("the next snapshot writes the new replica's history and makes no duplicate",
              sample && sample->position.x == 8.0f && client.CopyCount() == 2);
    }

    std::cout << "\nTEST CASE: ClientApplySnapshotSystem writes every snapshot of a frame, and drops unknown kinds\n";
    {
        Client client;
        client.Frame({
            {.tick = 1, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 1.0f, 0.0f, 0.0f),
                                    EntryAt(kBoss, ReplicatedKind::Boss, 0.0f, 0.0f, 0.0f)}},
            {.tick = 2, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 2.0f, 0.0f, 0.0f)}}
        });
        Check("a new player listed in both snapshots gets one replica, not two", client.CopyCount() == 1);
        const ServerTransformSample* first = client.SampleOf(kPlayer, 1);
        const ServerTransformSample* second = client.SampleOf(kPlayer, 2);
        Check("its history holds both ticks, at x = 1 and x = 2",
              first && first->position.x == 1.0f && second && second->position.x == 2.0f);
        Check("firstServerTick is the oldest snapshot, 1, and lastSeenTick the newest, 2",
              client.PendingOf(kPlayer) && client.PendingOf(kPlayer)->firstServerTick == 1 &&
              client.IdOf(kPlayer) && client.IdOf(kPlayer)->lastSeenTick == 2);
        Check("its transform starts at the oldest sample, x = 1",
              client.TransformOf(kPlayer) && client.TransformOf(kPlayer)->position.x == 1.0f);
        Check("the boss, listed only in the older snapshot, died within the frame: no replica", !client.CopyOf(kBoss));

        NET::SnapshotEntry unknown = EntryAt({.index = 9, .version = 1}, ReplicatedKind::Player, 0.0f, 0.0f, 0.0f);
        unknown.kind = static_cast<std::uint8_t>(ReplicatedKind::Count);
        client.Frame({{.tick = 3, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 2.0f, 0.0f, 0.0f), unknown}}});
        Check("an entry of unknown kind gets no replica", client.CopyCount() == 1 && !client.CopyOf({.index = 9, .version = 1}));
        client.Frame({{.tick = 4, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 2.0f, 0.0f, 0.0f), unknown}}});
        Check("the unknown kind is logged once, not once per snapshot", client.Count("unknown kind 3") == 1);
    }

    std::cout << "\nTEST CASE: ClientApplySnapshotSystem lets a late snapshot fill its hole\n";
    {
        Client client;
        client.Frame({{.tick = 10, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 10.0f, 0.0f, 0.0f)}}});
        client.Frame({{.tick = 12, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 12.0f, 0.0f, 0.0f)}}});
        Check("tick 11 is missing so far", client.SampleOf(kPlayer, 11) == nullptr);

        /* Tick 11 arrives late, and lists a boss that the newer tick 12 no longer lists */
        client.Frame({{.tick = 11, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 11.0f, 0.0f, 0.0f),
                                               EntryAt(kBoss, ReplicatedKind::Boss, 0.0f, 0.0f, 0.0f)}}});
        const ServerTransformSample* late = client.SampleOf(kPlayer, 11);
        Check("the late tick 11 fills its slot at x = 11", late && late->position.x == 11.0f);
        Check("lastSeenTick stays 12: a late snapshot never lowers it",
              client.IdOf(kPlayer) && client.IdOf(kPlayer)->lastSeenTick == 12);
        Check("the max stays 12, and nothing counts as dropped",
              client.MaxTick().maxServerTick == 12 && client.MaxTick().droppedOld == 0);
        Check("the boss gets no replica: the newest snapshot does not list it", !client.CopyOf(kBoss));
        Check("the late snapshot marks nothing gone", client.LiveCount() == 1);
    }

    std::cout << "\nTEST CASE: ClientApplySnapshotSystem drops a snapshot older than the history holds, and counts it\n";
    {
        Client client;
        client.Frame({{.tick = 20, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 20.0f, 0.0f, 0.0f)}}});
        Check("tick 20 raises the max to 20", client.MaxTick().maxServerTick == 20 && client.MaxTick().droppedOld == 0);

        client.Frame({{.tick = 12, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 12.0f, 0.0f, 0.0f)}}});
        Check("tick 12 is 8 ticks old, as far back as 8 slots reach: dropped and counted",
              client.MaxTick().droppedOld == 1 && client.SampleOf(kPlayer, 12) == nullptr);
        Check("the dropped tick leaves tick 20's sample in the shared slot", client.SampleOf(kPlayer, 20) != nullptr);

        client.Frame({{.tick = 13, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 13.0f, 0.0f, 0.0f)}}});
        Check("tick 13, 7 ticks old, still fits and is written",
              client.SampleOf(kPlayer, 13) != nullptr && client.MaxTick().droppedOld == 1);

        client.Frame({{.tick = 20, .entries = {}}});
        Check("a repeat of tick 20 is not counted, and marks nothing gone: the max did not rise",
              client.MaxTick().droppedOld == 1 && client.LiveCount() == 1);

        client.Frame({});
        Check("a frame with no snapshot counts no drop", client.MaxTick().droppedOld == 1);
    }

    std::cout << "\nTEST CASE: ClientApplySnapshotSystem orders a frame's snapshots by tick, not by arrival\n";
    {
        Client client;
        /* Unreliable messages can arrive out of order: the newer one first */
        client.Frame({
            {.tick = 5, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 5.0f, 0.0f, 0.0f)}},
            {.tick = 4, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 4.0f, 0.0f, 0.0f),
                                    EntryAt(kBoss, ReplicatedKind::Boss, 0.0f, 0.0f, 0.0f)}}
        });
        Check("the max is 5 though tick 4 came after it, with no drop",
              client.MaxTick().maxServerTick == 5 && client.MaxTick().droppedOld == 0);
        Check("both samples are written", client.SampleOf(kPlayer, 4) && client.SampleOf(kPlayer, 5));
        Check("firstServerTick is 4 and the transform starts at x = 4",
              client.PendingOf(kPlayer) && client.PendingOf(kPlayer)->firstServerTick == 4 &&
              client.TransformOf(kPlayer) && client.TransformOf(kPlayer)->position.x == 4.0f);
        Check("the boss, missing from tick 5, gets no replica", !client.CopyOf(kBoss));
    }

    std::cout << "\nTEST CASE: ClientApplySnapshotSystem keeps applying across the server tick's wrap\n";
    {
        Client client;
        /* Seeded close to the wrap: from 0, a first tick of 2^31 or more would read as old (see dev-notes/snapshots.md, E5.9) */
        client.world.GetResources().Get<NET::MaxSnapshotTick>().maxServerTick = 0xFFFFFFF0u;
        client.Frame({{.tick = 0xFFFFFFFFu, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 1.0f, 0.0f, 0.0f)}}});
        /* Tick 0 is skipped as if lost: a sample of tick 0 reads as an empty slot (E6.3) */
        client.Frame({{.tick = 1, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 3.0f, 0.0f, 0.0f)}}});
        Check("tick 1 after 0xFFFFFFFF raises the max, with no drop",
              client.MaxTick().maxServerTick == 1 && client.MaxTick().droppedOld == 0);
        const ServerTransformSample* sample = client.SampleOf(kPlayer, 1);
        Check("tick 1's sample is written, with 0xFFFFFFFF's still held",
              sample && sample->position.x == 3.0f && client.SampleOf(kPlayer, 0xFFFFFFFFu));
        Check("the same single replica, still live", client.CopyCount() == 1 && client.LiveCount() == 1);
    }

    std::cout << "\nTEST CASE: ServerTransformHistorySample interpolates between the samples around now\n";
    {
        /* One unit a tick along x, so a sample of tick N sits at x = N */
        const ServerTransformHistoryComponent history = HistoryAlongX({{8, 8.0f}, {9, 9.0f}, {10, 10.0f}, {11, 11.0f}});
        TransformComponent out{};
        Check("tick 10 plus 0.5 interpolates to x = 10.5",
              ServerTransformHistorySample(history, 10, 0.5f, false, out) == ServerTransformSampleResult::Interpolated &&
              Near(out.position.x, 10.5f));
        Check("tick 10 plus 0 lands exactly on tick 10's sample",
              ServerTransformHistorySample(history, 10, 0.0f, false, out) == ServerTransformSampleResult::Interpolated &&
              out.position.x == 10.0f);
        Check("tick 8 plus 0.25, the oldest pair, interpolates to x = 8.25",
              ServerTransformHistorySample(history, 8, 0.25f, false, out) == ServerTransformSampleResult::Interpolated &&
              Near(out.position.x, 8.25f));
    }

    std::cout << "\nTEST CASE: ServerTransformHistorySample interpolates across a lost snapshot\n";
    {
        /* Tick 11 never arrived, so 10 and 12 are the samples around tick 11 */
        const ServerTransformHistoryComponent history = HistoryAlongX({{9, 9.0f}, {10, 10.0f}, {12, 12.0f}});
        TransformComponent out{};
        Check("tick 11 interpolates halfway from 10 to 12, x = 11",
              ServerTransformHistorySample(history, 11, 0.0f, false, out) == ServerTransformSampleResult::Interpolated &&
              Near(out.position.x, 11.0f));
        Check("tick 11 plus 0.5 gives x = 11.5",
              ServerTransformHistorySample(history, 11, 0.5f, false, out) == ServerTransformSampleResult::Interpolated &&
              Near(out.position.x, 11.5f));
    }

    std::cout << "\nTEST CASE: ServerTransformHistorySample extrapolates past the newest sample, up to the cap\n";
    {
        const ServerTransformHistoryComponent history = HistoryAlongX({{9, 9.0f}, {10, 10.0f}});
        TransformComponent out{};
        Check("2 ticks past the newest keeps the same speed: x = 12, Extrapolated",
              ServerTransformHistorySample(history, 12, 0.0f, false, out) == ServerTransformSampleResult::Extrapolated &&
              Near(out.position.x, 12.0f));
        Check("6 ticks past, the cap itself, is still Extrapolated: x = 16",
              ServerTransformHistorySample(history, 16, 0.0f, false, out) == ServerTransformSampleResult::Extrapolated &&
              Near(out.position.x, 16.0f));
        Check("10 ticks past stops at the cap: x = 16, Held",
              ServerTransformHistorySample(history, 20, 0.0f, false, out) == ServerTransformSampleResult::Held &&
              Near(out.position.x, 16.0f));
        /* The edge case: now lands exactly on the newest sample, so the extrapolation runs with t = 1 */
        Check("exactly on the newest sample draws it exactly",
              (ServerTransformHistorySample(history, 10, 0.0f, false, out), out.position.x == 10.0f));
    }

    std::cout << "\nTEST CASE: ServerTransformHistorySample holds when it cannot extrapolate\n";
    {
        TransformComponent out{};
        const ServerTransformHistoryComponent history = HistoryAlongX({{9, 9.0f}, {10, 10.0f}});
        Check("a gone replica holds at its last sample, x = 10, and never extrapolates",
              ServerTransformHistorySample(history, 12, 0.0f, true, out) == ServerTransformSampleResult::Held &&
              out.position.x == 10.0f);
        Check("a gone replica still interpolates toward its last sample, x = 9.5",
              ServerTransformHistorySample(history, 9, 0.5f, true, out) == ServerTransformSampleResult::Interpolated &&
              Near(out.position.x, 9.5f));

        const ServerTransformHistoryComponent single = HistoryAlongX({{10, 10.0f}});
        Check("one sample gives no speed to extrapolate from: holds at x = 10",
              ServerTransformHistorySample(single, 12, 0.0f, false, out) == ServerTransformSampleResult::Held &&
              out.position.x == 10.0f);

        const ServerTransformHistoryComponent fresh = HistoryAlongX({{10, 10.0f}, {11, 11.0f}});
        Check("before the oldest sample, a new replica holds at the oldest, x = 10",
              ServerTransformHistorySample(fresh, 5, 0.0f, false, out) == ServerTransformSampleResult::Held &&
              out.position.x == 10.0f);

        TransformComponent untouched{.position = MATH::Vec3(7.0f, 7.0f, 7.0f)};
        Check("an empty history holds and leaves the transform alone",
              ServerTransformHistorySample(ServerTransformHistoryComponent{}, 10, 0.0f, false, untouched) ==
              ServerTransformSampleResult::Held && untouched.position.x == 7.0f);
    }

    std::cout << "\nTEST CASE: ServerTransformHistorySample turns the orientation and keeps the scale\n";
    {
        ServerTransformHistoryComponent history{};
        WriteServerTransformHistorySample(history, 10, MATH::Vec3(0.0f, 0.0f, 0.0f), kIdentity);
        /* A quarter turn about y: w = cos 45, j = sin 45 */
        WriteServerTransformHistorySample(history, 11, MATH::Vec3(0.0f, 0.0f, 0.0f),
                                          MATH::Quaternion(0.70710678f, MATH::Vec3(0.0f, 0.70710678f, 0.0f)));
        TransformComponent out{.scale = MATH::Vec3(3.0f, 3.0f, 3.0f)};
        ServerTransformHistorySample(history, 10, 0.5f, false, out);
        /* Halfway is an eighth turn: w = cos 22.5, j = sin 22.5 */
        Check("halfway through a quarter turn is an eighth turn about y",
              Near(out.orientation.w, 0.92387953f) && Near(out.orientation.j, 0.38268343f) &&
              Near(out.orientation.i, 0.0f) && Near(out.orientation.k, 0.0f));
        Check("the scale stays 3: a sample holds no scale", out.scale.x == 3.0f && out.scale.y == 3.0f);
    }

    std::cout << "\nTEST CASE: ServerTransformHistorySample works across the server tick's wrap\n";
    {
        /* Tick 0 is left out, as if lost: a sample of tick 0 reads as an empty slot */
        const ServerTransformHistoryComponent history =
            HistoryAlongX({{0xFFFFFFFEu, 0.0f}, {0xFFFFFFFFu, 1.0f}, {1, 3.0f}});
        TransformComponent out{};
        Check("0xFFFFFFFE plus 0.5 interpolates to x = 0.5",
              ServerTransformHistorySample(history, 0xFFFFFFFEu, 0.5f, false, out) ==
              ServerTransformSampleResult::Interpolated && Near(out.position.x, 0.5f));
        Check("0xFFFFFFFF plus 0.5 interpolates across the wrap toward tick 1: x = 1.5",
              ServerTransformHistorySample(history, 0xFFFFFFFFu, 0.5f, false, out) ==
              ServerTransformSampleResult::Interpolated && Near(out.position.x, 1.5f));
        Check("tick 3, past the wrap, extrapolates from 0xFFFFFFFF and 1: x = 5",
              ServerTransformHistorySample(history, 3, 0.0f, false, out) == ServerTransformSampleResult::Extrapolated &&
              Near(out.position.x, 5.0f));
    }

    std::cout << "\nTEST CASE: AdvanceInterpolationTick waits for the first snapshot, then places the clock\n";
    {
        NET::SnapshotInterpolationClock clock{};
        NET::MaxSnapshotTick max{};
        const NET::InterpolationClockStep waiting = NET::AdvanceInterpolationTick(clock, max, 1.0f);
        Check("with no snapshot yet it does not start, and runs at rate 1",
              !clock.started && waiting.rate == 1.0f && !waiting.reset);

        max.maxServerTick = 100;
        const NET::InterpolationClockStep first = NET::AdvanceInterpolationTick(clock, max, 0.0f);
        Check("the first snapshot places it kInterpolationDelayTicks behind, at tick 95 plus 0",
              clock.started && clock.interpolatedTick == 95 && clock.fraction == 0.0f);
        Check("the first placing is not a reset", !first.reset);
    }

    std::cout << "\nTEST CASE: AdvanceInterpolationTick runs at exactly 1 when snapshots arrive on time\n";
    {
        /* One frame per server tick, and each tick arrives the frame it is sent */
        ClockRun run;
        run.Run(10.0f);
        Check("the rate stays exactly 1 for 10 s", run.rateMin == 1.0f && run.rateMax == 1.0f);
        Check("no resets, and no starved frames", run.resets == 0 && run.starved == 0);
        Check("the clock ends exactly 5 ticks behind the newest, less this frame's step of 1",
              Near(run.Delay(), static_cast<float>(NET::kInterpolationDelayTicks) - 1.0f));
    }

    std::cout << "\nTEST CASE: AdvanceInterpolationTick under jitter, at 144 fps\n";
    {
        ClockRun run;
        run.frameSeconds = 1.0f / 144.0f;
        /* 30 ms plus up to 2 ticks of jitter */
        run.latency = [](const std::uint32_t n) { return 0.030f + Noise(n) * 2.0f / 60.0f; };
        run.Run(2.0f);
        run.ForgetRates();
        run.Run(10.0f);
        Check("the rate stays within the clamp, 0.85 to 1.1", run.rateMin >= 0.85f && run.rateMax <= 1.1f);
        Check("after settling it stays within 0.95 to 1.05", run.rateMin >= 0.95f && run.rateMax <= 1.05f);
        Check("time never moves backward", !run.wentBackward);
        Check("no resets, and no starved frames", run.resets == 0 && run.starved == 0);
    }

    std::cout << "\nTEST CASE: AdvanceInterpolationTick settles after a 50 ms slowdown, without overshoot\n";
    {
        ClockRun run;
        run.frameSeconds = 1.0f / 144.0f;
        /* Ticks sent after 5 s take 50 ms longer to arrive */
        run.latency = [](const std::uint32_t n) { return n >= 300 ? 0.080f : 0.030f; };
        run.Run(5.0f);
        float lowestAfterStep = 0.0f;
        float worstAfterStep = 0.0f;
        float worstAfterSettle = 0.0f;
        const std::uint32_t settleFrame = run.frame + 144;
        for (std::uint32_t i = 0; i < 144 * 5; ++i)
        {
            run.Step();
            lowestAfterStep = std::fmin(lowestAfterStep, run.clock.averageError);
            worstAfterStep = std::fmax(worstAfterStep, run.clock.averageError);
            if (run.frame >= settleFrame)
            {
                worstAfterSettle = std::fmax(worstAfterSettle, std::fabs(run.clock.averageError));
            }
        }
        std::cout << "        averageError after the slowdown: lowest " << lowestAfterStep << ", highest "
            << worstAfterStep << ", largest from 1 s after it " << worstAfterSettle << "\n";
        Check("the slowdown pushes averageError below -0.5, so the clock had to slow down", lowestAfterStep < -0.5f);
        Check("averageError never overshoots past +0.5 ticks", worstAfterStep <= 0.5f);
        Check("from 1 s after the slowdown, averageError stays within 0.5 ticks", worstAfterSettle <= 0.5f);
        Check("time never moves backward, no resets, and no starved frames",
              !run.wentBackward && run.resets == 0 && run.starved == 0);
    }

    std::cout << "\nTEST CASE: AdvanceInterpolationTick starves no frame at 5% loss\n";
    {
        ClockRun run;
        run.frameSeconds = 1.0f / 144.0f;
        run.latency = [](const std::uint32_t n) { return 0.030f + Noise(n) / 60.0f; };
        run.lost = [](const std::uint32_t n) { return Noise(n + 7777u) < 0.05f; };
        run.Run(10.0f);
        Check("no starved frames over 10 s", run.starved == 0);
        Check("no resets, and time never moves backward", run.resets == 0 && !run.wentBackward);
    }

    std::cout << "\nTEST CASE: AdvanceInterpolationTick resets past 30 ticks of error, and steers below it\n";
    {
        ClockRun run;
        run.Run(1.0f);
        run.max.maxServerTick += 20;
        const NET::InterpolationClockStep steer = NET::AdvanceInterpolationTick(run.clock, run.max, 0.0f);
        Check("a jump of 20 ticks steers: no reset, and the clock speeds up", !steer.reset && run.clock.averageError > 0.0f);

        run.max.maxServerTick += 100;
        const NET::InterpolationClockStep jump = NET::AdvanceInterpolationTick(run.clock, run.max, 0.0f);
        Check("a jump of 100 ticks resets the clock", jump.reset);
        Check("the reset places it 5 behind the newest, with no error left",
              run.clock.interpolatedTick == run.max.maxServerTick - NET::kInterpolationDelayTicks &&
              run.clock.fraction == 0.0f && run.clock.averageError == 0.0f);
    }

    std::cout << "\nTEST CASE: AdvanceInterpolationTick survives the server tick's wrap\n";
    {
        ClockRun run;
        /* 600 frames on time from 256 ticks before the wrap. The max is seeded as if tick base had arrived */
        run.base = 0xFFFFFF00u;
        run.max.maxServerTick = run.base;
        run.Run(10.0f);
        Check("the clock crossed the wrap", run.clock.interpolatedTick < 0x1000u);
        Check("the rate stayed exactly 1 across it", run.rateMin == 1.0f && run.rateMax == 1.0f);
        Check("no resets, and time never moved backward", run.resets == 0 && !run.wentBackward);
    }

    std::cout << "\nTEST CASE: ClientShowSpawnedReplicasSystem shows a replica when the clock reaches its first tick\n";
    {
        Client client(true);
        bool shownEarly = false;
        bool shownLate = false;
        std::uint32_t shownAt = 0;
        for (std::uint32_t k = 0; k <= 10; ++k)
        {
            const std::uint32_t tick = 100 + k;
            client.Frame({{.tick = tick, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, static_cast<float>(tick),
                                                             0.0f, 0.0f)}}});
            const bool hidden = client.PendingOf(kPlayer) != nullptr;
            const bool reached = !NET::IsNewerTick(100, client.Clock().interpolatedTick);
            if (!hidden && !reached) shownEarly = true;
            if (hidden && reached) shownLate = true;
            if (!hidden && shownAt == 0) shownAt = tick;
        }
        Check("it stays hidden while the clock is behind tick 100", !shownEarly);
        Check("it is shown on the frame the clock reaches tick 100", !shownLate && shownAt != 0);
        const std::optional<Entity> player = client.CopyOf(kPlayer);
        Check("the shown replica has a RenderableComponent",
              player && client.world.GetComponent<RenderableComponent>(*player) != nullptr);
        const TransformComponent* transform = client.TransformOf(kPlayer);
        Check("snapshot interpolation then draws it at the clock's tick: x equals interpolatedTick",
              transform && Near(transform->position.x, static_cast<float>(client.Clock().interpolatedTick)));
    }

    std::cout << "\nTEST CASE: ClientDestroyGoneReplicasSystem destroys a replica when the clock reaches its goneTick\n";
    {
        Client client(true);
        std::uint32_t tick = 100;
        for (; tick <= 110; ++tick)
        {
            client.Frame({{.tick = tick, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, static_cast<float>(tick),
                                                             0.0f, 0.0f)}}});
        }
        const std::optional<Entity> player = client.CopyOf(kPlayer);

        /* Tick 111 no longer lists the player, so its goneTick is 111 */
        bool destroyedEarly = false;
        bool destroyedLate = false;
        bool heldCounted = false;
        for (; tick <= 125; ++tick)
        {
            client.Frame({{.tick = tick, .entries = {}}});
            const bool alive = player && client.world.DoesEntityExist(*player);
            const bool reached = !NET::IsNewerTick(111, client.Clock().interpolatedTick);
            if (!alive && !reached) destroyedEarly = true;
            if (alive && reached) destroyedLate = true;
            if (client.world.GetResources().Get<ClientReplicationStats>().held != 0) heldCounted = true;
        }
        Check("it lives on while the clock is behind its goneTick", player && !destroyedEarly);
        Check("it is destroyed on the frame the clock reaches its goneTick", !destroyedLate &&
              !client.world.DoesEntityExist(*player));
        Check("its holds while it waits are not counted as held", !heldCounted);
    }

    std::cout << "\nTEST CASE: a one-tick projectile whose only snapshot arrives with the next one is never created\n";
    {
        Client client;
        constexpr NET::ServerEntity shot{.index = 7, .version = 1};
        client.Frame({
            {.tick = 1, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 0.0f, 0.0f, 0.0f),
                                    EntryAt(shot, ReplicatedKind::Projectile, 0.0f, 0.0f, 0.0f)}},
            {.tick = 2, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 0.0f, 0.0f, 0.0f)}}
        });
        Check("the projectile gets no replica", !client.CopyOf(shot));
        Check("the client holds only the player's replica", client.CopyCount() == 1 && client.LiveCount() == 1);
    }

    std::cout << "\nTEST CASE: a one-tick projectile in its own frame is shown at its tick and destroyed one tick later\n";
    {
        Client client(true);
        constexpr NET::ServerEntity shot{.index = 7, .version = 1};
        constexpr std::uint32_t shotTick = 105;
        std::optional<Entity> replica;
        bool shownEarly = false;
        bool shownAtItsTick = false;
        bool destroyedEarly = false;
        bool destroyedLate = false;
        for (std::uint32_t tick = 100; tick <= 125; ++tick)
        {
            std::vector<NET::SnapshotEntry> entries{EntryAt(kPlayer, ReplicatedKind::Player, 0.0f, 0.0f, 0.0f)};
            if (tick == shotTick) entries.push_back(EntryAt(shot, ReplicatedKind::Projectile, 0.0f, 0.0f, 0.0f));
            client.Frame({{.tick = tick, .entries = entries}});
            if (tick == shotTick) replica = client.CopyOf(shot);
            if (!replica) continue;

            const std::uint32_t now = client.Clock().interpolatedTick;
            const bool reachedShot = !NET::IsNewerTick(shotTick, now);
            const bool reachedGone = !NET::IsNewerTick(shotTick + 1, now);
            const bool alive = client.world.DoesEntityExist(*replica);
            const bool shown = alive && client.world.GetComponent<PendingSpawnComponent>(*replica) == nullptr;
            if (shown && !reachedShot) shownEarly = true;
            if (shown && reachedShot && !reachedGone) shownAtItsTick = true;
            if (!alive && !reachedGone) destroyedEarly = true;
            if (alive && reachedGone) destroyedLate = true;
        }
        Check("the projectile gets a replica from its one snapshot", replica.has_value());
        Check("it stays hidden while the clock is behind its tick", !shownEarly);
        Check("it is shown while the clock is at its tick", shownAtItsTick);
        Check("it lives on until the clock reaches the next tick, its goneTick", !destroyedEarly);
        Check("it is destroyed on the frame the clock reaches its goneTick",
              !destroyedLate && replica && !client.world.DoesEntityExist(*replica));
    }

    std::cout << "\nTEST CASE: with snapshot interpolation off, ClientInterpolateReplicasSystem draws each replica's newest sample\n";
    {
        Client client(true);
        for (std::uint32_t tick = 100; tick <= 110; ++tick)
        {
            client.Frame({{.tick = tick, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, static_cast<float>(tick),
                                                             0.0f, 0.0f)}}});
        }
        const ClientReplicationStats onStats = client.Stats();
        Check("with snapshot interpolation on, the shown replica interpolates", onStats.isSnapshotInterpolationEnabled && onStats.interpolated > 0);

        client.SetSnapshotInterpolation(false);
        client.Frame({{.tick = 111, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 111.0f, 0.0f, 0.0f)}}});
        const TransformComponent* raw = client.TransformOf(kPlayer);
        Check("the replica jumps to the newest sample, x = 111, not the clock's tick",
              raw && Near(raw->position.x, 111.0f));
        Check("a raw frame counts no interpolated, extrapolated or held frame",
              client.Stats().interpolated == onStats.interpolated && client.Stats().extrapolated == onStats.extrapolated &&
              client.Stats().held == onStats.held);
        Check("the stats record snapshot interpolation as off", !client.Stats().isSnapshotInterpolationEnabled);

        client.Frame({});
        const TransformComponent* frozen = client.TransformOf(kPlayer);
        Check("a frame with no new snapshot keeps the newest sample, x = 111",
              frozen && Near(frozen->position.x, 111.0f));

        client.SetSnapshotInterpolation(true);
        client.Frame({{.tick = 112, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 112.0f, 0.0f, 0.0f)}}});
        const TransformComponent* interpolated = client.TransformOf(kPlayer);
        Check("switching back interpolates again: x is at the clock's tick, behind the newest sample",
              interpolated && Near(interpolated->position.x, static_cast<float>(client.Clock().interpolatedTick) +
                              client.Clock().fraction) && interpolated->position.x < 111.0f);
    }

    std::cout << "\nTEST CASE: ClientInterpolateReplicasSystem counts the frames raw drawing would freeze or skip\n";
    {
        Client client(true);
        const auto Counts = [&client](const std::uint32_t frozen, const std::uint32_t skipped)
        {
            return client.Stats().rawFrozen == frozen && client.Stats().rawSkipped == skipped;
        };
        client.Frame({{.tick = 100, .entries = {}}});
        Check("the clock starts on the first snapshot", client.Clock().started);
        Check("the first frame counts nothing: it has no earlier tick to compare with", Counts(0, 0));
        client.Frame({{.tick = 101, .entries = {}}});
        Check("one new snapshot is neither frozen nor skipped", Counts(0, 0));
        client.Frame({});
        Check("a frame with no new snapshot counts as frozen", Counts(1, 0));
        client.Frame({{.tick = 102, .entries = {}}, {.tick = 103, .entries = {}}});
        Check("a frame with two new snapshots counts as skipped", Counts(1, 1));
        client.Frame({{.tick = 103, .entries = {}}});
        Check("a repeat of the newest tick counts as frozen", Counts(2, 1));
        client.Frame({{.tick = 101, .entries = {}}});
        Check("a late snapshot below the max counts as frozen", Counts(3, 1));
        client.Frame({{.tick = 107, .entries = {}}});
        Check("a jump of four ticks counts as one skipped frame", Counts(3, 2));
        client.SetSnapshotInterpolation(false);
        client.Frame({});
        Check("the counts run with snapshot interpolation off too", Counts(4, 2));
    }

    std::cout << "\nTEST CASE: the [Replicas] line names the switch and ends with the raw counts\n";
    {
        Client client(true);
        client.SetSnapshotInterpolation(false);
        for (std::uint32_t tick = 100; tick < 170; ++tick) client.Frame({{.tick = tick, .entries = {}}});
        Check("a second of frames prints one line that says 'Snapshot Interpolation: off'",
              client.Count("[Replicas] Snapshot Interpolation: off |") == 1);
        Check("one snapshot a frame shows no frozen or skipped frame", client.Count("| raw frozen 0 skipped 0\n") == 1);
    }

    /* Two players at a tick, for the tag cases. mine has index 0, which is a real entity and not an empty id */
    constexpr NET::ServerEntity mine{.index = 0, .version = 1};
    constexpr NET::ServerEntity theirs{.index = 9, .version = 1};
    const auto twoPlayers = [&mine, &theirs](const std::uint32_t tick) -> NET::SnapshotNetMessage
    {
        return {.tick = tick, .entries = {EntryAt(theirs, ReplicatedKind::Player, 1.0f, 0.0f, 0.0f),
                                          EntryAt(mine, ReplicatedKind::Player, 2.0f, 0.0f, 0.0f)}};
    };

    std::cout << "\nTEST CASE: ClientTagLocalPlayerSystem tags the player when the Welcome arrives before its replica\n";
    {
        Client client;
        client.Welcome(mine);
        client.Frame({});
        Check("with no replica yet, nothing is tagged", client.TagCount() == 0);
        client.Frame({twoPlayers(1)});
        client.Frame({twoPlayers(2)});
        Check("the player's replica is tagged one frame after it is created", client.IsTagged(mine));
        Check("the other player's replica is not", !client.IsTagged(theirs) && client.TagCount() == 1);
    }

    std::cout << "\nTEST CASE: ClientTagLocalPlayerSystem tags the player when its replica exists before the Welcome\n";
    {
        Client client;
        client.Frame({twoPlayers(1)});
        client.Frame({twoPlayers(2)});
        Check("with no Welcome yet, nothing is tagged", client.CopyCount() == 2 && client.TagCount() == 0);
        client.Welcome(mine);
        client.Frame({twoPlayers(3)});
        Check("the frame after the Welcome tags the player's replica", client.IsTagged(mine));
        for (std::uint32_t tick = 4; tick <= 10; ++tick) client.Frame({twoPlayers(tick)});
        Check("it stays the only tagged entity over later frames", client.IsTagged(mine) && client.TagCount() == 1);
    }

    std::cout << "\nTEST CASE: ClientTagLocalPlayerSystem ignores a replica with the player's index and another version\n";
    {
        Client client;
        client.Welcome({.index = theirs.index, .version = theirs.version + 1});
        client.Frame({twoPlayers(1)});
        client.Frame({twoPlayers(2)});
        Check("nothing is tagged", client.CopyCount() == 2 && client.TagCount() == 0);
    }

    for (const bool online : {false, true})
    {
        std::cout << "\nTEST CASE: FollowCameraSystem trails " << (online ? "a client's replica" : "the offline player") << "\n";
        const MATH::Vec3 start(50.0f, 0.0f, -30.0f);
        const MATH::Vec3 moved(60.0f, 0.0f, -30.0f);

        CameraRun run(online, start);
        const MATH::Vec3 firstEye = run.Frame(0.1f);
        const MATH::Vec3 seen = run.world.GetResources().Get<Camera>().view * start;
        Check("the first frame looks straight at the player, with no glide from the origin",
              std::fabs(seen.x) < 1e-3f && std::fabs(seen.y) < 1e-3f && seen.z < 0.0f);
        Check("a player who stands still leaves the camera still", NearPoint(run.Frame(0.1f), firstEye));

        run.MovePlayer(moved);
        const MATH::Vec3 oneFrame = run.Frame(0.1f);
        const float travelled = oneFrame.x - firstEye.x;
        Check("after the player moves 10 m, one frame covers only part of it", travelled > 0.1f && travelled < 9.9f);
        Check("the camera slides without changing height or depth",
              NearPoint(oneFrame, MATH::Vec3(oneFrame.x, firstEye.y, firstEye.z)));

        CameraRun faster(online, start);
        faster.Frame(0.1f);
        faster.MovePlayer(moved);
        faster.Frame(0.05f, 0.25f);
        Check("two frames of 0.05 s cover the same as one of 0.1 s, at any FixedStepAlpha",
              NearPoint(faster.Frame(0.05f, 0.75f), oneFrame));

        for (int frame = 0; frame < 100; ++frame) run.Frame(0.1f);
        const MATH::Vec3 rested = run.Frame(0.1f);
        Check("the camera comes to rest 10 m along, over the player",
              NearPoint(rested, MATH::Vec3(firstEye.x + 10.0f, firstEye.y, firstEye.z)));

        /* A new component moves the player to another archetype, as showing a replica does */
        run.world.AddComponent<CopyMarkerComponent>(run.player, {1});
        run.MovePlayer(start);
        Check("the camera still follows after the player changes archetype", run.Frame(0.1f).x < rested.x - 0.1f);
        run.MovePlayer(moved);
        for (int frame = 0; frame < 100; ++frame) run.Frame(0.1f);

        run.world.DestroyEntity(run.player);
        Check("with no player, the camera stays where it is", NearPoint(run.Frame(0.1f), rested));
    }

    std::cout << "\nTEST CASE: FollowCameraSystem follows the offline player between two fixed steps\n";
    {
        CameraRun atStart(false, MATH::Vec3(0.0f, 0.0f, 0.0f));
        CameraRun between(false, MATH::Vec3(0.0f, 0.0f, 0.0f));
        between.world.GetComponent<TransformComponent>(between.player)->position = MATH::Vec3(4.0f, 0.0f, 0.0f);
        const MATH::Vec3 eye = atStart.Frame(0.1f);
        Check("an alpha of 0.25 puts the target a quarter of the way through the step",
              NearPoint(between.Frame(0.1f, 0.25f), MATH::Vec3(eye.x + 1.0f, eye.y, eye.z)));
    }

    std::cout << "\nTEST CASE: ReadNetworkSettings reads --fake-network for a client or a server\n";
    {
        const ParsedArguments plain = ParseArguments({"--connect", "127.0.0.1"});
        Check("a client with no flag has no fake network", plain.settings && !plain.settings->fakeNetwork);

        const ParsedArguments home = ParseArguments({"--connect", "127.0.0.1", "--fake-network", "30,5,30,0"});
        const std::optional<FakeNetworkSettings> homeNetwork = home.settings ? home.settings->fakeNetwork : std::nullopt;
        Check("30,5,30,0 reads lag 30 ms, jitter 5 ms average and 30 ms max, loss 0%",
              homeNetwork && homeNetwork->lagMs == 30 && Near(homeNetwork->jitterAverageMs, 5.0f) &&
              Near(homeNetwork->jitterMaxMs, 30.0f) && Near(homeNetwork->lossPercent, 0.0f));
        Check("the client's own settings stay as --connect gave them",
              home.settings && home.settings->role == NetworkRole::Client && home.settings->host == "127.0.0.1");

        const ParsedArguments wifi = ParseArguments({"--fake-network", "60,15.5,80,2.5", "--connect", "127.0.0.1:27021"});
        const std::optional<FakeNetworkSettings> wifiNetwork = wifi.settings ? wifi.settings->fakeNetwork : std::nullopt;
        Check("the flag may come before --connect, and takes decimals: 15.5 ms and 2.5%",
              wifiNetwork && wifiNetwork->lagMs == 60 && Near(wifiNetwork->jitterAverageMs, 15.5f) &&
              Near(wifiNetwork->jitterMaxMs, 80.0f) && Near(wifiNetwork->lossPercent, 2.5f) &&
              wifi.settings->port == 27021);

        const ParsedArguments full = ParseArguments({"--connect", "127.0.0.1", "--fake-network", "0,0,0,100"});
        Check("all zeros and a loss of exactly 100 are allowed", full.settings && full.settings->fakeNetwork);

        const ParsedArguments lossy = ParseArguments({"--server", "--fake-network", "0,0,0,5"});
        const std::optional<FakeNetworkSettings> lossyNetwork = lossy.settings ? lossy.settings->fakeNetwork : std::nullopt;
        Check("a server takes the flag: 0,0,0,5 reads no lag and loss 5%",
              lossy.settings && lossy.settings->role == NetworkRole::Server && lossyNetwork &&
              lossyNetwork->lagMs == 0 && Near(lossyNetwork->lossPercent, 5.0f));
        const ParsedArguments plainServer = ParseArguments({"--server"});
        Check("a server with no flag has no fake network", plainServer.settings && !plainServer.settings->fakeNetwork);
        Check("the flag on a server still checks its values", Rejects({"--server", "--fake-network", "30,5,30,101"}));
        Check("the flag with no role is rejected", Rejects({"--fake-network", "30,5,30,0"}));
        Check("the flag with no value is rejected", Rejects({"--connect", "127.0.0.1", "--fake-network"}));
        Check("two numbers are rejected", Rejects({"--connect", "127.0.0.1", "--fake-network", "30,5"}));
        Check("five numbers are rejected", Rejects({"--connect", "127.0.0.1", "--fake-network", "30,5,30,0,1"}));
        Check("an empty number is rejected", Rejects({"--connect", "127.0.0.1", "--fake-network", "30,,30,0"}));
        Check("a trailing comma is rejected", Rejects({"--connect", "127.0.0.1", "--fake-network", "30,5,30,"}));
        Check("a unit after a number is rejected", Rejects({"--connect", "127.0.0.1", "--fake-network", "30,5ms,30,0"}));
        Check("a decimal lag is rejected: GNS takes whole ms",
              Rejects({"--connect", "127.0.0.1", "--fake-network", "30.5,5,30,0"}));
        Check("a negative lag is rejected", Rejects({"--connect", "127.0.0.1", "--fake-network", "-1,5,30,0"}));
        Check("a negative jitter is rejected", Rejects({"--connect", "127.0.0.1", "--fake-network", "30,-5,30,0"}));
        Check("jitterMax below jitterAverage is rejected",
              Rejects({"--connect", "127.0.0.1", "--fake-network", "30,40,30,0"}));
        Check("a loss over 100 is rejected", Rejects({"--connect", "127.0.0.1", "--fake-network", "30,5,30,101"}));
    }

    std::cout << "\n" << (failures == 0 ? Pass : Fail) << checks - failures << " of " << checks
        << " checks passed" << Reset << "\n";
    return failures == 0 ? 0 : 1;
}

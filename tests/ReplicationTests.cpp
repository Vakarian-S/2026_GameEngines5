/*
 * Tests for the client side of replication: ServerEntityMap now, and IsNewerTick and
 * ApplySnapshotSystem as E5 adds them. Built as their own program.
 *
 * They use the ECS and the net messages but no GNS, so this target builds on Win32 as well as x64.
 * EcsTests stays about the ECS itself.
 *
 * One program, one test: it counts its own checks and returns non zero if any of them fail.
 */

#include <cmath>
#include <initializer_list>
#include <iostream>
#include <optional>
#include <sstream>

#include "core/Components.h"
#include "ecs/CommandBuffer.h"
#include "ecs/Entity.h"
#include "ecs/Phase.h"
#include "ecs/Query.h"
#include "ecs/SystemRegistry.h"
#include "ecs/World.h"
#include "game/KindVisualTable.h"
#include "game/ReplicationComponents.h"
#include "game/ServerEntityMap.h"
#include "game/systems/ApplySnapshotSystem.h"
#include "net/NetMessageInbox.h"
#include "net/NetMessages.h"
#include "net/ServerEntity.h"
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

    /** A client World as BossFightScene builds one, with ApplySnapshotSystem and its resources, and no GNS */
    struct Client
    {
        World world{WorldConfig{64, 64 * 1024}};
        SystemRegistry systems{world};
        /** What the client's systems printed */
        std::ostringstream log;

        Client()
        {
            world.GetResources().Insert<NET::NetMessageInbox<NET::SnapshotNetMessage>>();
            world.GetResources().Insert<ServerEntityMap>();
            world.GetResources().Insert<NET::LastSnapshotTick>();
            world.GetResources().Insert<KindVisualTable>(KindVisualTable{.visuals = {{
                {.renderable = {}, .scale = 1.0f},
                {.renderable = {}, .scale = 3.0f},
                {.renderable = {}, .scale = kTestProjectileScale},
            }}});
            systems.Add(Phase::Update, std::make_unique<ApplySnapshotSystem>(world));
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

        /** @return the client's record of the last applied snapshot and the skipped ones */
        const NET::LastSnapshotTick& LastSnapshot()
        {
            return world.GetResources().Get<NET::LastSnapshotTick>();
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

    std::cout << "\nTEST CASE: ApplySnapshotSystem creates a copy per entry, with its kind's scale\n";
    {
        Client client;
        Check("a frame with an empty inbox creates nothing", (client.Frame({}), client.CopyCount() == 0));

        NET::SnapshotEntry boss = EntryAt(kBoss, ReplicatedKind::Boss, 0.0f, 0.0f, -4.0f);
        /* A quarter turn about y: x y z w = 0, sin 45, 0, cos 45 */
        boss.orientation = {0.0f, 0.70710678f, 0.0f, 0.70710678f};
        client.Frame({{.tick = 1, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 1.0f, 2.0f, 3.0f), boss}}});
        Check("the first snapshot creates two copies", client.CopyCount() == 2);

        const TransformComponent* player = client.TransformOf(kPlayer);
        Check("the player copy sits at the entry's position, (1, 2, 3)",
              player && player->position.x == 1.0f && player->position.y == 2.0f && player->position.z == 3.0f);
        Check("the player copy has the Player scale, 1", player && player->scale.x == 1.0f && player->scale.z == 1.0f);
        const TransformComponent* bossCopy = client.TransformOf(kBoss);
        Check("the boss copy has the Boss scale on all three axes, 3",
              bossCopy && bossCopy->scale.x == 3.0f && bossCopy->scale.y == 3.0f && bossCopy->scale.z == 3.0f);
        Check("the boss copy's orientation lands x y z w as i j k w",
              bossCopy && Near(bossCopy->orientation.i, 0.0f) && Near(bossCopy->orientation.j, 0.70710678f) &&
              Near(bossCopy->orientation.k, 0.0f) && Near(bossCopy->orientation.w, 0.70710678f));
        const std::optional<Entity> playerCopy = client.CopyOf(kPlayer);
        const ServerEntityComponent* id = playerCopy ? client.world.GetComponent<ServerEntityComponent>(*playerCopy) : nullptr;
        Check("the copy records its server entity and the snapshot's tick",
              id && id->serverEntity.index == 1 && id->serverEntity.version == 1 && id->lastSeenTick == 1);
    }

    std::cout << "\nTEST CASE: ApplySnapshotSystem moves existing copies, and destroys the unlisted ones\n";
    {
        Client client;
        client.Frame({{.tick = 1, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 1.0f, 2.0f, 3.0f),
                                              EntryAt(kBoss, ReplicatedKind::Boss, 0.0f, 0.0f, 0.0f)}}});
        const std::optional<Entity> before = client.CopyOf(kPlayer);

        client.Frame({{.tick = 2, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 4.0f, 5.0f, 6.0f),
                                              EntryAt(kBoss, ReplicatedKind::Boss, 0.0f, 0.0f, 0.0f)}}});
        const TransformComponent* player = client.TransformOf(kPlayer);
        Check("the next snapshot moves the copy to (4, 5, 6)",
              player && player->position.x == 4.0f && player->position.y == 5.0f && player->position.z == 6.0f);
        Check("it moves the same local entity, and creates no new copy",
              before && Is(client.CopyOf(kPlayer), *before) && client.CopyCount() == 2);

        client.Frame({{.tick = 3, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 4.0f, 5.0f, 6.0f)}}});
        Check("a snapshot without the boss destroys its copy", client.CopyCount() == 1 && !client.CopyOf(kBoss));
        Check("the player copy stays", client.CopyOf(kPlayer).has_value());

        client.Frame({});
        Check("a frame with no snapshot keeps every copy", client.CopyCount() == 1);

        client.Frame({{.tick = 4, .entries = {}}});
        Check("an empty snapshot destroys every copy", client.CopyCount() == 0);
    }

    std::cout << "\nTEST CASE: ApplySnapshotSystem keeps one copy when a server index is reused in one snapshot\n";
    {
        Client client;
        client.Frame({{.tick = 1, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 0.0f, 0.0f, 0.0f)}}});
        const std::optional<Entity> oldCopy = client.CopyOf(kPlayer);

        /* The server freed index 1 and gave it to a projectile, version 2, between two snapshots */
        constexpr NET::ServerEntity reused{.index = 1, .version = 2};
        client.Frame({{.tick = 2, .entries = {EntryAt(reused, ReplicatedKind::Projectile, 7.0f, 0.0f, 0.0f)}}});
        Check("the old copy is destroyed and the new one created: exactly one copy", client.CopyCount() == 1);
        Check("the old copy is gone", oldCopy && !client.world.DoesEntityExist(*oldCopy));
        const TransformComponent* projectile = client.TransformOf(reused);
        Check("the new copy is found by version 2, with the Projectile scale",
              projectile && projectile->scale.x == kTestProjectileScale && projectile->position.x == 7.0f);

        client.Frame({{.tick = 3, .entries = {EntryAt(reused, ReplicatedKind::Projectile, 8.0f, 0.0f, 0.0f)}}});
        Check("the next snapshot moves it and makes no duplicate",
              client.CopyCount() == 1 && client.TransformOf(reused) && client.TransformOf(reused)->position.x == 8.0f);
    }

    std::cout << "\nTEST CASE: ApplySnapshotSystem applies only the newest snapshot of a frame, and drops unknown kinds\n";
    {
        Client client;
        client.Frame({
            {.tick = 1, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 1.0f, 0.0f, 0.0f),
                                    EntryAt(kBoss, ReplicatedKind::Boss, 0.0f, 0.0f, 0.0f)}},
            {.tick = 2, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 2.0f, 0.0f, 0.0f)}}
        });
        Check("two snapshots in one frame: only the last applies, so only the player has a copy",
              client.CopyCount() == 1 && !client.CopyOf(kBoss));
        Check("the player copy sits where the last snapshot put it",
              client.TransformOf(kPlayer) && client.TransformOf(kPlayer)->position.x == 2.0f);

        NET::SnapshotEntry unknown = EntryAt({.index = 9, .version = 1}, ReplicatedKind::Player, 0.0f, 0.0f, 0.0f);
        unknown.kind = static_cast<std::uint8_t>(ReplicatedKind::Count);
        client.Frame({{.tick = 3, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 2.0f, 0.0f, 0.0f), unknown}}});
        Check("an entry of unknown kind gets no copy", client.CopyCount() == 1 && !client.CopyOf({.index = 9, .version = 1}));
        client.Frame({{.tick = 4, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 2.0f, 0.0f, 0.0f), unknown}}});
        Check("the unknown kind is logged once, not once per snapshot", client.Count("unknown kind 3") == 1);
    }

    std::cout << "\nTEST CASE: ApplySnapshotSystem drops a snapshot that is not newer, and counts it\n";
    {
        Client client;
        client.Frame({{.tick = 10, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 10.0f, 0.0f, 0.0f)}}});
        Check("tick 10 applies, and becomes the last applied tick",
              client.LastSnapshot().lastAppliedTick == 10 && client.LastSnapshot().droppedOld == 0);

        /* An older snapshot that arrived late lists the boss, so applying it would create a copy */
        client.Frame({{.tick = 9, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 9.0f, 0.0f, 0.0f),
                                              EntryAt(kBoss, ReplicatedKind::Boss, 0.0f, 0.0f, 0.0f)}}});
        Check("tick 9 after 10 is dropped: no boss copy, and the player stays at x = 10",
              !client.CopyOf(kBoss) && client.TransformOf(kPlayer) && client.TransformOf(kPlayer)->position.x == 10.0f);
        Check("the drop is counted, and the last applied tick stays 10",
              client.LastSnapshot().droppedOld == 1 && client.LastSnapshot().lastAppliedTick == 10);

        client.Frame({{.tick = 10, .entries = {}}});
        Check("tick 10 again is a repeat: dropped, so the player copy survives an empty snapshot",
              client.CopyCount() == 1 && client.LastSnapshot().droppedOld == 2);

        client.Frame({});
        Check("a frame with no snapshot counts no drop", client.LastSnapshot().droppedOld == 2);
    }

    std::cout << "\nTEST CASE: ApplySnapshotSystem picks the newest tick in a frame, not the last to arrive\n";
    {
        Client client;
        /* Unreliable messages can arrive out of order: the newer one first */
        client.Frame({
            {.tick = 5, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 5.0f, 0.0f, 0.0f)}},
            {.tick = 4, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 4.0f, 0.0f, 0.0f),
                                    EntryAt(kBoss, ReplicatedKind::Boss, 0.0f, 0.0f, 0.0f)}}
        });
        Check("tick 5 applies though tick 4 came after it: the player sits at x = 5, with no boss",
              client.TransformOf(kPlayer) && client.TransformOf(kPlayer)->position.x == 5.0f && !client.CopyOf(kBoss));
        Check("the older snapshot in the same frame is not counted as a drop",
              client.LastSnapshot().lastAppliedTick == 5 && client.LastSnapshot().droppedOld == 0);
    }

    std::cout << "\nTEST CASE: ApplySnapshotSystem keeps applying across the server tick's wrap\n";
    {
        Client client;
        /* Seeded close to the wrap: from 0, a first tick of 2^31 or more would read as old (see PLAN.md, E5.9) */
        client.world.GetResources().Get<NET::LastSnapshotTick>().lastAppliedTick = 0xFFFFFFF0u;
        client.Frame({{.tick = 0xFFFFFFFFu, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 1.0f, 0.0f, 0.0f)}}});
        client.Frame({{.tick = 0, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 2.0f, 0.0f, 0.0f)}}});
        Check("tick 0 after 0xFFFFFFFF applies, and moves the copy",
              client.LastSnapshot().lastAppliedTick == 0 && client.TransformOf(kPlayer) &&
              client.TransformOf(kPlayer)->position.x == 2.0f && client.LastSnapshot().droppedOld == 0);
        client.Frame({{.tick = 1, .entries = {EntryAt(kPlayer, ReplicatedKind::Player, 3.0f, 0.0f, 0.0f)}}});
        Check("tick 1 then applies too, with the same single copy",
              client.CopyCount() == 1 && client.TransformOf(kPlayer) && client.TransformOf(kPlayer)->position.x == 3.0f);
    }

    std::cout << "\n" << (failures == 0 ? Pass : Fail) << checks - failures << " of " << checks
        << " checks passed" << Reset << "\n";
    return failures == 0 ? 0 : 1;
}

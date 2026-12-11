# Snapshots as unreliable messages

> **Legacy doc.** Written when this feature was finished, and never updated since. The code may have changed, so parts of it may no longer be accurate.

Epic E5 of the networking plan, which built the Boss Fight Scene over Valve's GameNetworkingSockets
and ended on 2026-12-10. Committed in ca7f211 (2026-12-04). "E5.M" below means a task of that plan, and "E5"
or "E6.8" a part of another epic; README.md maps each epic to its note. The section below is the
epic's whole plan section.

**The epic:** Snapshots as unreliable messages, mirrored on the client through a `ServerEntity` lookup and drawn raw.

**Done when:** Both clients show the boss and both players, with visible jitter.

## E5. Snapshots as unreliable messages

**The problem.** The server simulates the fight, but no client sees it: each client spawns and
simulates its own Mario and boss. E5 sends the server's state to every client as unreliable
snapshots, and the client draws copies of the server's entities instead. Designed 2026-12-02. Each
task's decisions are in its "settled" note below.

| task | title |
|---|---|
| E5.1 | The client receive split |
| E5.2 | Tick rate and send rate |
| E5.3 | The snapshot layout |
| E5.4 | One message per snapshot |
| E5.5 | `ReplicatedComponent` and `ServerEntityComponent` |
| E5.6 | The server sends snapshots |
| E5.7 | The client applies snapshots |
| E5.8 | `ServerEntityMap`, an array indexed by server index |
| E5.9 | Old snapshots, and one "tick" word for inputs and snapshots |
| E5.10 | The client stops simulating |
| E5.11 | R restarts offline only |
| E5.12 | The checks |

Build order: E5.1, E5.2, E5.3, E5.4, E5.5, E5.8, E5.6, E5.7, E5.10, E5.9, E5.11, E5.12. E5.8 comes
before E5.7, which uses it. E5.4 has no code of its own: its log line goes into E5.6's system.
E5.10 moved ahead of E5.9 on 2026-12-03, for a demo: it needs only E5.7, and E5.9's old-snapshot
drop and tick rename change nothing on screen.

**Notes from ROADMAP.md, for the design talk.**

**Snapshots.** A fixed, hand-written layout: a header (tick, entity count), then per entity a network
ID, a kind byte, a position and an orientation, written field by field, never as a `memcpy` of a
struct with padding. The client turns the kind byte into its own mesh, because an `AssetStore`
handle depends on load order and differs between processes. Only one writer and one reader know the
byte order, so a generic layout can replace them later. A generic layout needs ROADMAP.md, ECS Hardening row 8,
stable asset IDs, and a way to send components that point at other entities. Row 8 does not cover
that last one: it makes a type ID match between processes, but an entity handle is a slot index in
creation order, with no name to hash, so each World numbers its entities differently. E4.4 settled
the name both sides share: the server's own entity, sent as `NET::ServerEntity`. Two ways to use it, not designed in this plan (ROADMAP.md, Networking row 14): rewrite server entities into local handles as a packet loads, as EnTT's
`continuous_loader` does, or store the `ServerEntity` in the component and look it up on each
access, as Unreal sends object references as `FNetworkGUID`s.

**Settled below,** in E5.2 and E5.3: the tick rate, the send rate and the snapshot layout.

**Applying a snapshot, from E4's design talk.** The client finds the entity for each snapshot entry
by its `ServerEntity`. Profile three shapes at 110 and 1,000 networked entities, with spawns and
despawns in each snapshot: a query scan per entry, a sorted id-to-entity table built from one query
per snapshot in the frame arena, and a stored map kept in sync, as bevy_replicon's `ServerEntityMap`
does ([docs](https://docs.rs/bevy_replicon/latest/bevy_replicon/shared/server_entity_map/struct.ServerEntityMap.html)).
The profile needs the snapshot layout first.

**E5.8 settled, 2026-12-02: an array indexed by server index.** The prototype on branch
`proto/e5-lookup` (`findings.md`) ran the three shapes and an array, with full snapshots and churn.
Whole apply, µs per snapshot:

| entities, churn | query scan | sorted table | `unordered_map` | array |
|---|---|---|---|---|
| 28, 1 | 0.64 | 0.68 | 0.61 | 0.37 |
| 110, 5 | 4.45 | 4.48 | 2.35 | 1.49 |
| 1,000, 50 | 246.4 | 74.6 | 26.7 | 15.1 |

- The copy's `ServerEntityComponent` is the truth. The array is only an index into it. Each slot
  holds the server version and the local `Entity`. The array grows to the highest server index seen,
  so a heap World with no entity cap works too.
- One class, `ServerEntityMap`, hides the array behind find, insert, remove and rebuild.
- Remove clears a slot only when the versions match. Without this, a server index freed and reused in
  one snapshot loses its new copy's slot, and the next snapshot creates a duplicate.
- `World::Clear` leaves the array stale. A query over the copies would rebuild it. E5.11 keeps the
  client from clearing, so the rebuild waits until something clears a client World.
- No reverse map: the copy's component answers "which server entity is this copy".
- **Switch to a hash map** (replicon's shape, about 1.8 times the array's cost) when interest
  filtering arrives and the server's peak entity count is about 10 times what one client sees. The
  array then wastes memory, not speed. The class keeps the switch to one file. ROADMAP.md,
  Networking row 5.

**E5.1 settled, 2026-12-02: the client receive split.**
- `GNSClientConnectionEventSystem` keeps only the connection events. `ClientNetMessageReceiveSystem`
  receives, parses and fills one `NetMessageInbox<T>` per type, with `userData = 0`.
- The client receives in Update, not Fixed. After E5.10 the client simulates nothing in Fixed, and in
  Update a snapshot shows the frame it arrives. Client prediction would move it to Fixed.
- The sorter and every reader run in the same phase, because the sorter clears the inboxes first.
- Welcome, PlayerJoined and PlayerLeft lose their client log lines and get no inbox until a reader
  needs them (E5.10). The sorter skips them without a "dropped" line. A server-bound type logs
  "dropped".
- `check-join.ps1` and `check-input.ps1` read the client lines "welcome: player", "player X joined"
  and "player X left". They need a rework before this lands. Claude reworks them after E5.1's code
  is in: each player's name comes from the server line "connection X joined as player Y", with B
  started after A's join, and the two "hears joined/left" checks go.

**E5.2 settled, 2026-12-02: a 60 Hz tick and a snapshot every tick.**
- `NET::kSnapshotIntervalTicks = 1` in a shared net header. The send system skips ticks where
  `FixedTickCount.ticks % kSnapshotIntervalTicks != 0`, so a lower rate is a one-line change.
- At 3 players and 28 entities, 60 Hz costs about 60 KB/s per client, an estimate, under GNS's
  256 KB/s cap. Snapshots 17 ms apart let E6's buffer shrink toward 50 ms.
- Input stays at one message per tick.
- What others do: small matches send fast, big ones slow. Valorant ticks at 128 Hz with 10 players
  ([Riot](https://technology.riotgames.com/node/112)). Overwatch sends 63 updates a second with 12
  ([PC Gamer](https://pcgamer.com/overwatchs-high-bandwidth-update-is-live-heres-a-rundown-of-what-it-means)).
  Apex runs at 20 Hz with 60 ([EA](https://www.ea.com/games/apex-legends/news/servers-netcode-developer-deep-dive)).
  Fortnite aimed at 20 Hz in 2017 ([Epic](https://www.fortnite.com/news/fnbr-performance-update)),
  and later reports say about 30 Hz with no official number.
- **Drop to 30 or 20 Hz** when the player count grows and E8's stats line shows the KB/s or the server
  time per client over budget. ROADMAP.md, Networking row 6.

**E5.3 settled, 2026-12-02: full state each snapshot, raw floats.**
- `SnapshotNetMessage`: type `u8` (Snapshot = 6), tick `u32`, entity count `u16`, then per entity
  the `ServerEntity` (version `u32`, index `u32`), a kind `u8`, a position (3 `f32`) and an
  orientation (4 `f32`, x y z w). 7 bytes plus 37 per entity. `kProtocolVersion` stays 1, changed
  at build time (2026-12-03): this repo builds the only client and server, so no older peer exists
  yet. The first release to players starts bumping it.
- The entry holds plain float arrays, not `MATH` types, so `MessageTests` builds without
  MathLibrary on both platforms. The send and apply systems convert at their edges.
- `ByteWriter::WriteF32` and `ByteReader::ReadF32` go through `std::bit_cast` to `u32`, so floats
  share the integers' byte order.
- No "last input applied" in the header until prediction reads it, and no "owned by you" bit.
- No scale and no velocity: the kind fixes the scale, and E6 blends positions only.
- Full state fits the fight: 28 entities, 1,043 bytes, about 63 KB/s at 60 Hz. It reaches GNS's
  256 KB/s cap at about 100 entities, which the survival game passes. Delta snapshots are ROADMAP.md,
  Networking row 4.

**E5.4 settled, 2026-12-02: one message per snapshot.**
- The server sends each snapshot as one message with `NetSendMode::Unreliable`, which is GNS's
  `UnreliableNoNagle`, so it leaves at once. No Nagle mode is needed, which closes E4.6's open point.
- GNS sends UDP packets of at most 1,300 bytes by default (`MTU_PacketSize`,
  `csteamnetworkingsockets.cpp:87`). The space left for data is `k_ESteamNetworkingConfig_MTU_DataSize`,
  read once per connection. A snapshot over it prints "[Server] snapshot of N bytes spans several
  packets" once.
- One packet holds about 30 entities. Over that, GNS splits the message and drops all of it when any
  piece is lost (`steamnetworkingtypes.h:957`). At 5% packet loss, 2 packets lose about 10% of
  snapshots and 4 packets about 19%.
- No size cap: GNS takes up to 512 KB a message (`steamnetworkingtypes.h:846`).
- Splitting into messages of one packet each, as replicon does, waits for delta snapshots
  (ROADMAP.md, Networking row 4), because a lost piece breaks "missing from the snapshot means gone".

**E5.5 settled, 2026-12-02: `ReplicatedComponent` holds the kind, and no `RemoteTag`.**
- `game/ReplicationComponents.h` holds `enum class ReplicatedKind : std::uint8_t
  { Player, Boss, Projectile }`, `ReplicatedComponent { ReplicatedKind kind; }` for the server, and
  `ServerEntityComponent { NET::ServerEntity serverEntity; }` for the client's copies. It sits next to
  `Components.h`, not in a `components/` folder, changed at build time (2026-12-03). STATE.md,
  "Components and systems", has the layout rule.
- The server adds `ReplicatedComponent` where each kind is born: `SpawnBoss`,
  `AuthorizeAndCreatePlayerEntitiesSystem` and `ShootSystem`.
- One component, not a tag plus a kind, because a replicated entity without a kind cannot be sent.
- No `RemoteTag`: `ServerEntityComponent` already marks every copy, so `none<ServerEntityComponent>`
  filters the same way. Prediction would add a marker for "a copy the client also simulates".
- Rejected: working out the kind from existing tags at send time. Players and projectiles have no
  tag of their own.
- The kind is the game's, so it lives in `game/`. The wire carries a `u8`.
- A kind tells the client what to draw. The client's recipe is a table of mesh, material and scale
  per kind, built in E5.7. The server's recipe is its spawn code.
- Replicated components instead of a kind byte are ROADMAP.md, Networking row 7.

**E5.6 settled, 2026-12-02: one snapshot for all clients, sent last in Fixed.**
- `SnapshotSendSystem` is the last system in the server's Fixed list. It queries
  `TransformComponent` with `ReplicatedComponent` for the entries, and `ConnectionComponent` with
  `AuthorizedConnectionTag` for the recipients.
- It skips ticks off the send interval, and skips the build when no connection is authorized.
- It builds the bytes once and sends them to every authorized connection. Nothing in E5's snapshot
  differs per client. Delta snapshots and interest filtering need one per client (ROADMAP.md,
  Networking row 4).
- The command buffer plays back at the end of the phase (`SystemRegistry.cpp:79`), so an entity
  created this tick is first sent next tick, and one destroyed this tick is sent one last time. That
  is 17 ms late. Rejected: a new phase after playback for this.
- The entries vector lives in the system and is reused. `WriteNetMessage` still allocates the bytes
  each tick.
- `MTU_DataSize` is read once, from the first connection.

**E5.7 settled, 2026-12-02: `ApplySnapshotSystem`, with a last-seen tick on each copy.**
- `ApplySnapshotSystem` runs in the client's Update, right after `ClientNetMessageReceiveSystem`, and
  applies only the newest snapshot in the inbox. Each snapshot is full state, so an older one in the
  same frame holds nothing the newer one lacks.
- `ServerEntityComponent { NET::ServerEntity serverEntity; std::uint32_t lastSeenTick; }`. Each
  listed copy gets the snapshot's tick. A second pass over the copies destroys each one whose
  `lastSeenTick` differs, and removes it from `ServerEntityMap`. This is the prototype's "stamp".
  Rejected: a seen flag per map slot, because the destroy pass would walk the empty slots, and a set
  of seen entities built per snapshot, because it allocates.
- A missing copy is created through the command buffer, with `TransformComponent` (position and
  orientation from the entry, scale from the kind), the kind's `RenderableComponent` and
  `ServerEntityComponent`. Its reserved handle goes into the map at once (213e457).
- `Remove` clears a slot only when the versions match (E5.8's trap).
- `KindVisualTable`, a client resource filled by the scene: one `{ RenderableComponent, scale }` per
  `ReplicatedKind`, from `playerRenderable`, `bossRenderable` and `projectileRenderable`, with scales
  1, 3 and `kProjectileScale`. An unknown kind drops the entry and logs once.
- `DrawRenderablesSystem` needs no change.
- The last-seen tick goes away with explicit despawns (ROADMAP.md, Networking row 4).

**E5.9 settled, 2026-12-02: drop old snapshots, and one "tick" word for inputs and snapshots.**
- `net/Tick.h` holds `IsNewerTick(a, b)`: `static_cast<std::int32_t>(a - b) > 0`, so the check
  survives the `u32` wrap. Equal counts as not newer.
- `LastSnapshotTick { lastAppliedTick = 0; droppedOld = 0; }` is a client resource.
  `ApplySnapshotSystem` picks the newest snapshot in the inbox, skips it unless it is newer than
  `lastAppliedTick`, and counts the skip in `droppedOld` for E8's stats line, with no log.
- Inputs use the same words. `InputNetMessage::sequence` becomes `tick`, the client's
  `FixedTickCount`, and `SendInputNetMessageSystem` drops `nextSequence`. `InputSequenceComponent`
  becomes `InputTickComponent { lastAppliedTick = 0; }`, and `PlayerCommandFromClientSystem` checks
  with `IsNewerTick`. The wire layout does not change.
- The input's tick is the client's clock and the snapshot's is the server's. Each message's doc
  comment says whose. 0 means "none applied" on both, since `FixedTickCount` starts at 1.
- The comment on `lastApplied` in `game/Components.h:112` called it a Fixed step. The rename fixes it.
- A reconnect must reset `LastSnapshotTick`, because a new server starts at tick 1. Today a lost
  server ends the client, so the resource's comment says it.
- Ordering for interpolation is E6's `SnapshotBuffer`. E5 draws the newest snapshot raw.

**E5.10 settled, 2026-12-02: the client stops simulating.**
- Every role spawns the scenery: floor, walls, columns, torches. Only offline spawns the local Mario.
  The server and offline spawn the boss. The client spawns nothing that moves.
- The fight systems run in Fixed on the server and offline only. `LocalPlayerCommandSystem` runs
  offline only. The client runs `GNSClientConnectionEventSystem`, `ClientNetMessageReceiveSystem` and
  `ApplySnapshotSystem` in Update, and `SendInputNetMessageSystem` in Fixed. Every role draws.
- Welcome, PlayerJoined and PlayerLeft stay on the wire with no reader yet. Vakarian keeps
  PlayerJoined and PlayerLeft to show on screen later.
- Between E5.7 and E5.10 the client shows doubles: its local Mario and boss beside the server copies.
  The gap shows the round trip.
- Scenery spawned by each side on its own is sized to the demo. A map the server changes is
  ROADMAP.md, Networking row 8.

**E5.11 settled, 2026-12-02: R restarts offline only.**
- `BossFightScene::Update` runs `world.Clear()` and `SpawnEntities()` on R only when the role is
  Offline. A client cannot restart the server's fight, and a client clear would leave
  `ServerEntityMap` pointing at dead copies: the server's version still matches, so no copy would
  ever be created again.
- `ServerEntityMap::Find` also checks `world.DoesEntityExist` and treats a dead copy as not found, so
  any future clear path recreates the copies instead of losing them.
- E5.8's rebuild after `World::Clear` is not built in E5, because the client never clears.
- The server gets no restart in E5. E4.11's trap stays: a server-side restart must clear only the
  fight and keep the connection entities. ROADMAP.md, Networking row 9.

**E5.12 settled, 2026-12-02: four layers of checks.** Claude writes them after Vakarian's code is
in, and asks before each write.
- **`MessageTests`:** `WriteF32` and `ReadF32` round trip bit-exact (0, -0, 1.5, -1e30). A snapshot
  with 0 entries is 7 bytes, with 2 entries 81 bytes, fields in order, and reads back equal. A
  snapshot cut short by a byte, or whose count claims more entries than its bytes hold, reads as
  nothing. `InputNetMessage` stays 6 bytes after the rename.
- **`ReplicationTests`, a new target for both platforms** (the ECS, no GNS), so `EcsTests` stays about
  the ECS. `IsNewerTick` (2 vs 1, 1 vs 1, 0 vs `0xFFFFFFFF`). `ServerEntityMap`: find, wrong version,
  `Remove` with an old version keeps the slot, growth past its size, a dead local entity not found.
  `ApplySnapshotSystem` on a client World with snapshots pushed into the inbox by hand: creates
  copies with the kind's scale, moves them, destroys an unlisted one, a reused index leaves exactly
  one copy, an older snapshot is dropped and counted, an unknown kind is dropped.
- **`NetTests`:** E5.1 removes the client lines it reads (`NetTests.cpp:279` and 312). Names come
  from the server's "joined as player" line, and the "hears joined/left" checks go. New: each client
  World holds one copy per replicated server entity, and A's copy of its player moves after A sends
  MoveRight.
- **`scripts/check-snapshot.ps1`:** a server, client B, then client A, which holds D for 1.5 s, and a
  screenshot of each window. It checks for no "spans several packets" line, 0 leaked blocks, no
  [WARNING] and exit 0. Vakarian checks the screenshots and one live run for E5's "done when". Plus
  the agreed rework of `check-join.ps1` and `check-input.ps1`.

**Which Mario is the client's own, from E4's design talk.** No code reads it yet: with no
prediction and a fixed camera, every mirrored Mario updates the same way. The first reader decides
it, such as a highlight, a UI or prediction. Two options then. The client stores the `ServerEntity`
from its Welcome and tags the matching entry, which costs nothing per snapshot. Or each snapshot
entry carries an "owned by you" bit, as Unreal sends each connection its own role
(`AutonomousProxy`, from memory). The bit needs a snapshot built per client, so it is free only if
E5's delta against each client's acknowledgment already builds one. E4.8 stores nothing: the client
sends input from Connected, and the server drops it until the player exists. bevy_replicon 0.45.9
gives a client no "my player" either; the game marks it
([docs](https://docs.rs/bevy_replicon/latest/bevy_replicon/)).

**Names for server-to-client data, from E4's design talk.** Follow bevy_replicon 0.45.9, which marks
what the server sends with `Replicated` and inserts `Remote` "on every replicated entity" on the
client. A `ReplicatedTag` on a server entity puts it in the snapshots, and a `RemoteTag` on the
client's copy says the server owns its data. They are tags on the normal entities, not new types,
so one tag covers players, the boss and projectiles. A system like `ApplySnapshotSystem` writes the
copies' transforms. Client-to-server systems say `FromClient`, as E4.9's
`PlayerCommandFromClientSystem` does. E5's design talk settles the final names.

**Bandwidth, from E4's prototype and Valve's pages.** The raw layout (every entity's full state,
raw floats) is the cost, not the id. E4.4's `NetBench` numbers at 30 snapshots a second: 110
entities 124 KB/s per client, 1,000 entities 1,295 KB/s. The fight holds about 28 networked
entities (3 players, the boss, about 8 live projectiles each), about 1 KB a snapshot and 28 KB/s, an
estimate from the layout, not measured. For scale: WhistleOut lists Fortnite and Overwatch 2 at 100
MB an hour, about 28 KB/s, and Counter-Strike 2 at 250 MB, about 69 KB/s, without saying how it
measured ([guide](https://www.whistleout.com.au/Broadband/Guides/how-much-data-do-I-need-for-online-gaming)).
Valve's Source page gives clients 20 snapshots a second and a `rate` of 10,000 bytes a second for
DSL ([Source Multiplayer Networking](https://developer.valvesoftware.com/wiki/Source_Multiplayer_Networking)).
Source gets there with three things, which E5's layout should weigh in this order
([Networking Entities](https://developer.valvesoftware.com/wiki/Networking_Entities)):

1. **Delta against the last snapshot the client acknowledged.** Only changed fields travel, and a
   full snapshot goes only at the start or after heavy loss. The client acknowledges snapshots,
   client to server. Input repeats would need the opposite one: the server acknowledging inputs.
   Each can ride in the other side's message (the snapshot carries "last input applied", the input
   carries "last snapshot received"), so design them together, as two fields.
2. **A bit width per field.** A world coordinate takes up to 21 bits, a normal 12. One moving
   player's update came to 19 bytes, against 37 in our stand-in.
3. **Interest filtering.** Only entities a client can see or hear are sent.

Source ticks at 66 and sends 20 snapshots a second, so E5 can pick a send rate below the 60 Hz tick.
GNS caps a connection at 256 KB/s by default (`steamnetworkingtypes.h`, line 1238).

### What was built

- **E5.1.** `ClientNetMessageReceiveSystem` (`game/systems/`) receives from `ClientConnection` in the
  client's Update, right after `GNSClientConnectionEventSystem`. No client-bound type has an inbox
  yet, so it fills none. E5.3's `Snapshot` gets the first one. Welcome, PlayerJoined and PlayerLeft
  skip with no log. An unknown type, RequestConnection and Input print "[Client] dropped a message
  from server". The switch has no `default`, so a new message type shows up in it.
  `GNSClientConnectionEventSystem` keeps only the connection events.
- **E5.2.** `net/SendRates.h` holds `NET::kSnapshotIntervalTicks = 1`, with a `static_assert` that it
  is at least 1, because E5.6 takes a `%` by it. The 60 Hz tick still lives in two constants,
  `kTicksPerSecond` in `ServerApplication.cpp` and `FixedStep::kFixedTimeStep`. They must agree, and
  the first change to the tick rate merges them.
- **E5.3.** `ByteWriter::WriteF32` and `ByteReader::ReadF32` go through `std::bit_cast`.
  `SnapshotEntry` and `SnapshotNetMessage` sit in `NetMessages.h`. The struct has no count, because
  the wire count is `entries.size()` and a second copy could disagree. The reader checks
  `size == 7 + count * 37` before `reserve`, so a count larger than the bytes allocates nothing.
  `FinishReadingNetMessage` takes the message by value and moves it out, so the reader never copies
  the entries. The client sorts snapshots into `NetMessageInbox<SnapshotNetMessage>`, and the server
  drops them.
- **E5.5.** `game/ReplicationComponents.h` holds `ReplicatedKind`, with its wire values written
  out, plus `ReplicatedComponent` and `ServerEntityComponent`. `SpawnBoss`,
  `AuthorizeAndCreatePlayerEntitiesSystem` and `ShootSystem` add `ReplicatedComponent`. Offline gets
  it too, and nothing sends it there. Server players have no `GunComponent` yet, so no projectile
  reaches a snapshot until E7 gives them one.
- **E5.8.** `game/ServerEntityMap.h` holds a vector of `{version, local Entity}` slots, indexed by
  the server index. Version 0 means empty, safe because the World starts every slot at version 1.
  `Find` returns nothing past the end, on a version mismatch, or for a dead local copy, so it covers
  E5.11's dead-copy check too. `Insert` grows the vector to the index. `Remove` clears only on a
  matching version. It lives in `game/` because it needs both `ecs` and `net`. The header
  forward-declares `World`. A copy reserved in the command buffer is not found until playback,
  because `DoesEntityExist` is false for a reserved handle. One snapshot never lists the same server
  entity twice, so the apply never looks one up before playback.
- **E5.6 and E5.4.** `SnapshotSendSystem` (`game/systems/`) runs last in the server's Fixed phase. In
  `BossFightScene` it is added after the shared fight systems, because the server branch runs
  before them. It skips off-interval ticks and ticks with no authorized connection. It keeps the
  `SnapshotNetMessage` as a member, so the entries vector keeps its memory, writes the bytes once,
  and sends them unreliably to each authorized connection. Orientation goes out as `i j k w`, which
  is x y z w. `ServerSocket::GetMaxUnfragmentedBytes` asks GNS for `MTU_DataSize` on a connection.
  GNS works it out on the asking side, from its own `MTU_PacketSize` setting (1,300 by default)
  minus its header, and measures nothing on the network. So every connection gives the same answer
  today, and the system reads it once. A bigger snapshot prints "spans several packets" once (E5.4).
- **E5.7.** `ApplySnapshotSystem` (`game/systems/`) runs in the client's Update, right after
  `ClientNetMessageReceiveSystem`. It applies `inbox.back()`, the newest by arrival, until E5.9
  compares ticks. The listed pass moves a found copy, or creates one through the command buffer and
  puts the reserved handle in `ServerEntityMap` at once. The destroy pass destroys each copy whose
  `lastSeenTick` differs from the snapshot's tick, and removes it from the map. `ReplicatedKind`
  ends in `Count`, which sizes `KindVisualTable` (`game/KindVisualTable.h`, a client resource the
  scene fills) and bounds the unknown-kind check. `Count` is never sent. The orientation converts
  as `Quaternion(w, Vec3(x, y, z))`.
- **E5.10 and E5.11.** `BossFightScene` decides by role:
  - `SpawnEntities` spawns the local Mario offline only, and the boss everywhere but the client.
    The scenery spawns for every role.
  - The eight fight systems run in Fixed everywhere but the client. `LocalPlayerCommandSystem` runs
    offline only.
  - The client runs the three receive systems in Update and `SendInputNetMessageSystem` in Fixed.
    Every role draws.
  - R clears and respawns offline only (E5.11), built in the same change because a stray R on a
    client would flicker the copies and respawn the scenery during a demo.
  - Server players still have no `GunComponent`, so a networked fight shows movement and the boss,
    and no shots, until E7.
- **E5.9.** `net/Tick.h` holds `IsNewerTick` and `LastSnapshotTick`. The resource sits in `net/`,
  not `game/`, because it is a net idea and the tests reach it without `game/`.
  - `ApplySnapshotSystem` picks the newest snapshot of the frame by `IsNewerTick`, through a pointer
    so nothing is copied. It skips it when it is not newer than `lastAppliedTick`, and counts that
    skip in `droppedOld`. An older snapshot in the same frame is replaced, not counted.
  - `InputNetMessage::sequence` became `tick`, the client's `FixedTickCount`.
    `SendInputNetMessageSystem` lost `nextSequence`. `InputSequenceComponent` became
    `InputTickComponent { lastAppliedTick }`, and `PlayerCommandFromClientSystem` compares through
    `IsNewerTick`. The wire layout is unchanged.
  - **Limit found in the tests:** `lastAppliedTick = 0` means "none yet", so a client's first
    snapshot must be within 2^31 ticks of 0. A client joining a server that has run more than about
    414 days at 60 Hz would read every snapshot as old. The same holds for inputs, against the
    client's own uptime. A "has applied" flag would remove it. No server runs that long today.

### What was checked

x64 Debug, 0 warnings. `check-includes.ps1` passes, and `run-tests.bat` passes in all four
configurations.

- **E5.1.** `NetTests` 50 of 50. Each player's name comes from the server's "joined as player" line.
  New checks: neither client drops the Welcome or the PlayerJoined, and a client logs "dropped" for
  an Input the server sends it while the other client logs nothing. The leave case waits on the
  server's connection count. `check-join.ps1` 16 of 16 and `check-input.ps1` 14 of 14 read names from
  the server's join lines in start order, and each adds "no client drops a message".
- **E5.2.** Builds with 0 warnings. No test, because a constant has no behaviour. E5.6's check covers it.
- **E5.3.** `MessageTests` 55 of 55 on x64 and Win32. New checks:
  - `WriteF32` and `ReadF32` round-trip 0, -0, 1.5 and -1e30 bit-exact, and 1.5 is written `3F C0 00 00`.
  - A 0-entry snapshot is 7 bytes. A 2-entry snapshot is 81 bytes, its fields are in the planned order, and it reads back equal.
  - These snapshots read as nothing: cut short by a byte, one extra byte, a count of 3 or of 1 over 2 entries' bytes, a count of 65,535 in 7 bytes, and a cut header.
  - `PeekMessageType` knows types 1 to 6.
  
  `NetTests`' clients get the snapshot inbox, and it passes 50 of 50. `run-tests.bat` passes in all
  four configurations, and `check-includes.ps1` is clean.
- **E5.5.** Builds with 0 warnings, `check-includes.ps1` is clean, and `run-tests.bat` passes in
  all four configurations. `NetTests` 51 of 51, with a new check: a server player carries
  `ReplicatedComponent` with kind Player.
- **E5.8.** A new `ReplicationTests` target (the ECS and the map, no GNS, both platforms), 15 of 15:
  find, a wrong version, an index past the end, version 0 on an empty slot, growth to index 200 that
  keeps earlier copies, `Remove` with an old version keeping the new copy's slot, a matching
  `Remove`, `Remove` past the end, a destroyed copy not found, and a reserved copy found only after
  playback. `run-tests.bat` builds it now, and passes in all four configurations.
- **E5.6.** `NetTests` 59 of 59. Its server sets `FixedTickCount` each tick and runs
  `SnapshotSendSystem` last. New checks: both clients receive a two-entity snapshot, which lists A's
  and B's players by server entity with kind Player. A's entry sits at the spawn point with the
  identity orientation, `0 0 0 1`, which confirms the wire order. The tick is a real server tick,
  no client drops a snapshot, and no split warning prints. `run-tests.bat` passes in all four
  configurations. `check-join.ps1` 16 of 16, and `check-input.ps1` 14 of 14, with no client
  dropping a snapshot. check-input needs nobody at the PC: in its first run, the user's typing went
  to client B's window, and B's player moved.
- **E5.7.** `ReplicationTests` 36 of 36. It now links MathLibrary and builds `ApplySnapshotSystem`
  on a client World with snapshots put in the inbox by hand. The 21 new checks:
  - An empty inbox creates nothing.
  - The first snapshot creates copies with each kind's scale (1, 3, 0.3), and a quarter turn lands as `i j k w`.
  - The next snapshot moves the same local entity.
  - An unlisted copy is destroyed, a frame with no snapshot keeps every copy, and an empty snapshot destroys all of them.
  - A server index reused with a new version leaves exactly one copy.
  - Two snapshots in one frame apply only the last.
  - An unknown kind gets no copy and logs once.

  `NetTests` 64 of 64: each client holds one copy per server player, at the spawn point with scale 1,
  and B's copy of A's player is destroyed after A leaves. `run-tests.bat` passes in all four
  configurations. The live scripts wait for E5.10, which changes what a client shows.
- **E5.10 and E5.11.** `run-tests.bat` passes in all four configurations, and `check-includes.ps1` is
  clean.
  - `check-join.ps1` 16 of 16, and `check-input.ps1` 14 of 14.
  - **New `scripts/check-snapshot.ps1`** (E5.12), 12 of 12. It runs a server, client B, then
    client A, which holds D, and takes three screenshots.
    - A goes first because Windows lets a script move focus once, then keeps it on the window it
      picked. Focusing B before A left A unfocusable.
    - In the screenshots, each client shows one boss and no local doubles. Before A moves, the two
      Marios overlap at the shared spawn point. After A holds D, both windows show A's Mario to the
      right and B's at the spawn point.
  - Offline, `run-game.ps1 -Scene 4`: Mario moves and shoots, and R resets the fight. Exit 0, 0
    leaked blocks, no warnings.
- **E5.9.** `ReplicationTests` 52 of 52, with 16 new checks:
  - `IsNewerTick` on 2 against 1, an equal tick, 1 against 0, and 0 against `0xFFFFFFFF`, both ways across the wrap.
  - Tick 9 after 10 is dropped and counted, and a repeat of 10 is dropped too. A frame with no snapshot counts nothing.
  - A frame whose inbox holds tick 5 before tick 4 applies 5 and counts no drop.
  - Snapshots keep applying across the wrap.

  `NetTests` 66 of 66: the input checks under the new names, plus input ticks `0xFFFFFFFF` then `1`
  across the wrap. `MessageTests` 55 of 55. `run-tests.bat` passes in all four configurations.
  `check-input.ps1` 14 of 14 and `check-snapshot.ps1` 12 of 12. One check-snapshot run lost
  client A's focus before its second screenshot, and the rerun passed.
- **E5.12.** Every check in its settled note is in, but one moved. "A's copy moves after A sends
  MoveRight" is checked by `check-snapshot.ps1`'s screenshots, not by NetTests. The NetTests server
  runs no movement systems, and adding them would rebuild the scene inside a network test. Also,
  `scripts/run-tests.bat` builds `ReplicationTests` now: it builds a fixed list of targets, and a
  new test program must join that list.
- **The recap** was graded on 2026-12-04, before the commit.

# Input as unreliable messages

> **Legacy doc.** Written when this feature was finished, and never updated since. The code may have changed, so parts of it may no longer be accurate.

Epic E4 of the networking plan, which built the Boss Fight Scene over Valve's GameNetworkingSockets
and ended on 2026-12-10. Committed in d83a51f (2026-12-02). "E4.M" below means a task of that plan, and "E5"
or "E6.8" a part of another epic; README.md maps each epic to its note. The section below is the
epic's whole plan section.

**The epic:** Input as unreliable messages: WASD on a client moves its player on the server.

**Done when:** The server logs each player moving from its own client's keys.

## E4. Input as unreliable messages

**The problem.** A client's WASD moves only the Mario in its own World. The server spawns a player
for each client, but nothing writes that player's `PlayerCommandComponent`, so it never moves. E4
sends each client's command to the server, and the server writes it into that client's player. Both
`Send` functions send reliable only today, and GNS may drop, reorder or duplicate an unreliable
message (`isteamnetworkingsockets.h`, lines 347 to 349). Agreed 2026-11-27.

The design talk covered E4.1 to E4.5, and E4.6 to E4.12 on 2026-12-01, after E4.5 was built.

**Prototype, 2026-11-27.** Claude built E4.1 to E4.5 in a scratch copy, not a branch, so the build
starts again from this plan. x64 Debug, 0 warnings: `EcsTests` 397 checks, `MessageTests` 29,
`NetTests` 26, `PhysicsTests` 235, `ArenaTests` 73, `MemoryMonitorTests` 81, `check-includes.ps1`
clean, `run-game.ps1 -Server -Scene 4 -Ticks 600` at 60.1 fps with 0 leaked blocks, and
`check-join.ps1` 15 of 15. What it changed in the design is written under each task.

**Living docs to update as the tasks land.** ECS.md: the four placeholder lines (40, 76, 80 to 84,
and the note at 133) and "The command buffer records into its own memory" (E4.3). STATE.md: rule 2's
list of GNS-free `net` files gains `ServerEntity.h` and `Inbox.h`, rule 12's "client table" becomes
the connection entities, and the ECS row names reserved creates (E4.3 to E4.5).
`scripts/check-includes.ps1`'s GNS-free list gains `include/net/ServerEntity.h` and
`include/net/Inbox.h`. ROADMAP.md's ECS Hardening row 3 leaves when E4.3 starts. ROADMAP.md's
`PlayerCommandSystem` (line 356) becomes `LocalPlayerCommandSystem` when E4.8 lands.

| task | title |
|---|---|
| E4.1 | Profiler frames on the server |
| E4.2 | `Query::Count` |
| E4.3 | A create that returns the real handle |
| E4.4 | Connection entities |
| E4.5 | Split `ServerReceiveSystem` |
| E4.6 | Unreliable sends |
| E4.7 | The `InputNetMessage` |
| E4.8 | The client sends its command |
| E4.9 | The server applies input |
| E4.10 | Lost inputs |
| E4.11 | Spawning by role |
| E4.12 | The checks |

### E4.1. Profiler frames on the server

`ServerApplication::Run` never calls `Profiler::BeginFrame` or `EndFrame`, so the server's profile
report prints "no frames recorded" (`Profiler.cpp`, line 173). `BeginFrame` becomes the first line of
each tick and `EndFrame` the last, after `frameCap.Wait()`, as in `Application::Run`. A new
"[Server]: Network" span covers `PollConnectionEvents` and the queue append, which run outside every
span today. It comes first, so the later tasks can be measured. The check:
`run-game.ps1 -Server -Scene 4 -Ticks 600` reports 600 frames at about 60 fps.

- **Chose ending the frame after `Wait` over ending it before,** so a frame means the same in both
  applications, and the fps line checks the server's pacing. The work time is the
  "[Server]: Fixed Update" span.
- **No over-budget frame dump on the server,** because nothing reads it yet.

### E4.2. `Query::Count`

`Query::Count()` adds up the row counts of the query's cached archetypes, so it reads no rows.
`AcceptClientsSystem` is its first caller, for E4.4's player cap. Bevy 0.20.1's `Query` has `count`
and `is_empty` ([docs](https://docs.rs/bevy/latest/bevy/ecs/system/struct.Query.html)). `IsEmpty`
waits for a caller. `EcsTests` checks a count across two archetypes, a count after a destroy plays
back, and 0 for an empty World.

### E4.3. A create that returns the real handle

ROADMAP.md, ECS, Hardening row 3. `CommandBuffer::CreateEntity` returns a placeholder that dies with
its pass (ECS.md, "Invariants worth protecting"), so a connection entity created on Connecting has no
real handle to serve as the client id. Bevy's `Commands::spawn(...).id()` returns an id that the same
system uses before the commands apply, and its docs imply Bevy allocates the id at record time
([docs](https://docs.rs/bevy/latest/bevy/ecs/system/struct.Commands.html)). Vakarian chose on
2026-11-27 to build it inside E4, because E4.4 is its first caller.

Bevy 0.20.1 spawns in two steps: its `EntityAllocator` hands out an id that "is valid and unique, but
it is not yet spawned", and a later `spawn_at` puts it in the World. The id has no location and
cannot be queried. An id that is never spawned leaks
([EntityAllocator](https://docs.rs/bevy/latest/bevy/ecs/entity/struct.EntityAllocator.html)).

The engine copies the two steps:

- `World::ReserveEntity()` takes a slot from the free list, or grows the table, and marks it
  `kReservedArchetype` (0xFFFE, next to `kInvalidArchetype`'s 0xFFFF). The handle is real.
- `World::CreateReserved(entity, values)` asserts the slot is reserved with a matching version, then
  finds the archetype, adds the row and copies the values. `CreateEntityByComponentIds` is
  `CreateReserved(ReserveEntity(), values)`.
- `World::ReleaseReserved(entity)` bumps the version and puts the slot back on the free list.
- `CommandBuffer(World&)` is bound to one World, and `SystemRegistry` builds its buffer with its own
  World. A recorded create calls `ReserveEntity` and returns that handle. `Playback()` calls
  `CreateReserved` for each create and uses every other target as it is. `Clear()` releases every create
  that did not play.
- `kPlaceholderBit`, `placeholderCount`, `created`, `Resolve` and `playedInto` go away.
- An `IsAlive(slot)` helper answers `archetype < kReservedArchetype`. `DoesEntityExist`, `Locate`,
  the `liveEntities` count and `World::Clear` use it.

- **Chose reserving in the World over patching handles inside component bytes,** because patching
  needs to know which fields of each component hold an `Entity`, and it never reaches handles kept
  in resources or locals.
- **Chose a buffer bound to its World over a World passed to each create,** because each World's
  `SystemRegistry` already owns one buffer. The 8 standalone buffers in `EcsTests` pass their World.
- **Chose releasing a dropped reservation over Bevy's leak,** because the slot table holds only
  `maxEntities` slots, 128 in the boss fight.
- **Chose a third archetype value over a reserved flag on `EntitySlot`,** so one field holds the
  slot's state, and no two fields can disagree. The flag would have cost nothing: it fits in the 2
  padding bytes after `archetype`. A fourth slot state would make a state field worth it.

Recording a create now writes the slot table, so ECS.md's rule "The command buffer records into its
own memory" no longer holds, along with its placeholder lines ("Placeholders are a flag bit", "A
placeholder is a command target, never a value", "A placeholder dies with the pass that made it").
When systems run on threads, `ReserveEntity` needs a lock, or a batch of free slots handed to each
buffer before the phase. The full-World assert now fires in the system that records the create.
`World::Clear` frees reserved slots too, which is safe because it runs after the playback.

`EcsTests`: a reserved handle is not alive before playback and is alive after, with the same index
and version; a handle stored in a component names the right entity after playback; `Clear()` without
playback returns the slot with a new version; a create and a destroy in one pass leave nothing.
ECS Hardening row 3 leaves ROADMAP.md when this task starts.

- **Measured in the prototype.** `EcsBench`, Release, the old and new exe alternated, the mean of 3
  runs with the cold one dropped. `Playback` stayed inside noise at every size. Recording creates
  (the `CullAndRespawn` span) rose from about 0.20 ms to 0.23 to 0.26 ms a frame at 100,000
  entities, and 2 to 3% at 10,000, inside noise. The free-list pop moved to record time, and
  playback did not get cheaper.
- **A buffer must be destroyed before its World,** because its destructor gives its reservations
  back. Scenes and tests already declare the World first.

### E4.4. Connection entities

Connection entities replace `ClientTable`, as in bevy_replicon 0.45.8, where each client is an entity
with `ConnectedClient`, and `AuthorizedClient` marks the ones whose protocol matched
([ConnectedClient](https://docs.rs/bevy_replicon/latest/bevy_replicon/shared/backend/connected_client/struct.ConnectedClient.html),
[AuthorizedClient](https://docs.rs/bevy_replicon/latest/bevy_replicon/server/struct.AuthorizedClient.html)).

- On Connecting, `AcceptClientsSystem` creates a connection entity with
  `ConnectionComponent { connection }`, the GNS number. Its `Entity` is the client id, as replicon's
  `ClientId` is `Client(Entity)`, and it never leaves the server. The system stores the `Entity`'s 8
  bytes in GNS with `SetConnectionUserData` (`isteamnetworkingsockets.h`, line 219), so every
  message from that connection carries its sender in `m_nConnUserData`. `ToBits` and `FromBits` in
  `ecs/Entity.h` pack the `Entity` into GNS's `int64`, as Bevy's `to_bits` does.
- On a good Hello, `ClientJoinSystem` adds an `AuthorizedConnectionTag` to it and spawns Mario with
  an `OwningConnectionComponent { Entity connection }`. It lives in `game/Components.h`, because
  `net` may include no engine module (`check-includes.ps1`), so it cannot name `Entity`.
- `Welcome`, `PlayerJoined` and `PlayerLeft` carry the player's `NET::ServerEntity { index, version }`
  in place of `clientId`: Mario's own handle on the server. There is no NetworkId counter and no
  `NetworkIdComponent`. `net/ServerEntity.h` includes no GNS header. `kProtocolVersion` stays 1:
  Vakarian chose on 2026-11-28 to raise it only once a build ships, because until then every client
  is built from the same code.
- On a leave, `AcceptClientsSystem` destroys the connection entity and its Mario. It finds the
  connection entity by reading the connection's user data with `ServerSocket::GetUserData` before it
  calls `Close`, not by a query. A query cannot see a connection entity whose Connecting is in the
  same tick, because it is still reserved, and the prototype leaked it. The user data inside the
  event (`m_info.m_nUserData`, `steamnetworkingtypes.h`, line 685) is a copy GNS takes when it queues
  the callback, so a leave queued before `SetUserData` ran would carry -1. `GetUserData` returns -1
  for a connection that never got an entity, and `Leave` then only closes it.
- `ServerApplication::CloseClients` queries the connection entities instead of the table's slots.
- The cap is a game rule. `kMaxPlayers` is a constant in `BossFightScene.cpp`, passed to
  `AcceptClientsSystem`'s constructor. The check is `connections.Count() + acceptedThisRun`, and only
  `AcceptClientsSystem` creates connection entities, so the local counter sees every create.

- **Vakarian chose connection entities over `ClientTable` on 2026-11-27,** to build the server the ECS
  way. Speed does not decide it: 8 clients fit in two cache lines either way.
- **Chose a cap passed by the scene over a constant in the system,** because the cap is the fight's
  rule. `NetTests` can pass 2 and turn away a third client.
- **Chose `Count()` plus a per-run counter over `Count()` alone,** because creates wait for the end of
  the phase (STATE.md rule 6), and two clients connecting in one tick would both see room.
- **Chose `OwningConnectionComponent { Entity }` over the GNS connection number,** so the GNS number
  lives only on the connection entity and in `net`. Input still finds its player in one query,
  because each inbox entry names its sender `Entity`, as replicon's `FromClient` names its client.
  `PlayerCommandFromClientSystem` (E4.9) reads it to apply only the owning connection's input, and `Leave` reads it to
  despawn what a leaver owned.
- **Vakarian chose `OwningConnectionComponent` over `OwnerComponent` on 2026-11-27,** because E7's
  projectiles get an owner too, the Mario that fired them. **And `AuthorizedConnectionTag` over
  `AuthorizedTag`,** because it sits on the connection entity. "Authorized" follows replicon's
  `AuthorizedClient`, and leaves room for a real check, such as a password, beyond the Hello.
- **Vakarian chose the server's `Entity` on the wire over a NetworkId counter on 2026-11-27,** as
  replicon names replicated entities by the server's entity and maps them on each client
  ([ServerEntityMap](https://docs.rs/bevy_replicon/latest/bevy_replicon/shared/server_entity_map/struct.ServerEntityMap.html)).
  It removes an id, and the version keeps a reused slot from matching a stale name. `ServerEntity` is
  its own type, so a client cannot pass it where its World expects an `Entity`. The client id stays
  on the server, as in replicon. A lobby list of clients with no player yet would make a client id on
  the wire worth it.
- **What the 8-byte name costs, measured.** `NetBench` in the prototype: a GNS loopback connection, a
  stand-in E5 snapshot (id, kind byte, 3 position floats, 4 orientation floats) sent unreliably 30
  times a second for 6 s, Release, the mean of 3 runs, every snapshot arrived. At 110 entities, 3,637
  bytes and 109 KB/s on the wire with a 4-byte id, 4,077 bytes and 124 KB/s with 8 bytes: 12% more
  bytes, and 3 packets a snapshot become 4. At 1,000 entities, 1,175 against 1,295 KB/s. Reading a
  snapshot and finding each id took 0.1 to 0.9 µs longer. GNS's wire rate is a moving average, so
  it is read after the queue drains. Packing the index and version into bits (`kMaxEntities` 128
  needs 7 bits of index) wins it back if E8 shows the packets matter.

Late joiners wait for E5's snapshots.

### E4.5. Split `ServerReceiveSystem`

`ServerReceiveSystem` reads the socket and does three jobs today, and only one system may call
`ServerSocket::Receive`, because one call takes every waiting message. After the split it only sorts:
it clears every inbox, then moves each message into the `NET::Inbox<type>` World resource for its
type. Each entry carries its sender `Entity`, read from `m_nConnUserData`. The sorter drops a message
whose sender fails `DoesEntityExist`, which also drops messages from a client that just left, and a
message of an unknown type. `ClientJoinSystem` reads
`Inbox<Hello>`: it drops a second Hello, closes a wrong version, and spawns and sends `Welcome` and
`PlayerJoined`. Its `AuthorizedConnectionTag` lands only at playback, so it keeps its own
`joinedThisRun` list, as `AcceptClientsSystem` keeps `acceptedThisRun`. Without it, the prototype
showed, two Hellos in one tick leave the first joiner unaware of the second, and a second Hello from
one client in the same tick passes the "already joined" check. `net/Inbox.h` includes no GNS header.
The network systems move to the front of Fixed: `AcceptClients`, `ServerReceive`, `ClientJoin`, then the input system, then `PlayerMove`.
`NetTests` adds `ClientJoinSystem` and its inbox, and its join checks pass unchanged. The client side
gets the same split in E5.

- **Chose one inbox per type over one shared list that each system filters,** so the sorter is the
  only place that switches on the type. It flips past about 20 message types, which would fill the
  64 resource slots.
- **Chose the front of Fixed for the network systems,** because input written after `PlayerMove`
  waits a tick.

### E4.6. Unreliable sends

A `NET::NetSendMode { Reliable, Unreliable }` enum goes in `NetMessages.h`, which both socket headers
already include and which includes no GNS header. `ServerSocket::Send` and `ClientConnection::Send`
take it as a required argument, and each `.cpp` turns it into a GNS flag: `Reliable` stays
`k_nSteamNetworkingSend_Reliable`, and `Unreliable` is `UnreliableNoNagle`. Every existing call
passes `Reliable`.

- **Chose a mode per send over a mode per message type,** as bevy_replicon 0.45.9 picks a channel
  when a type is registered (`add_client_message::<Ping>(Channel::Ordered)`,
  [docs](https://docs.rs/bevy_replicon/latest/bevy_replicon/)). `Send` takes raw bytes and does not
  know the type, and E8's switch sends snapshots both ways at runtime.
- **Chose an enum over a `SendUnreliable` function,** so E8 passes its switch straight through, and a
  third mode is one value, not a third function.
- **Chose no default argument,** because a new unreliable send that forgets the argument would go
  reliable, and loopback loses nothing, so no test would catch it.
- **Chose `UnreliableNoNagle` over `Unreliable`,** because GNS holds a small message for 5 ms by
  default (`steamnetworkingtypes.h`, lines 985 to 992 and 1246 to 1251), and input is one message a
  tick, with nothing to pack. **And over `UnreliableNoDelay`,** which also drops a message before the
  connection is up and returns `k_EResultIgnored`, so `Send`'s `false` would stop meaning a failure.
- **No unreliable mode with Nagle yet,** because no caller needs one. E5 may want it for a snapshot
  sent as several messages, with `NoNagle` on the tick's last one to flush, as GNS's docs suggest.

### E4.7. The `InputNetMessage`

`NetMessageType::Input = 5` and `InputNetMessage { uint32 sequence; uint8 heldActions; }`: 6 bytes on
the wire, the type byte included. One bit per action: four move bits (W, S, A, D) and four aim bits
(the arrows), named `kInputMoveUp` and so on. A free function `CommandFromHeldActions(uint8)` in
`game` builds the `PlayerCommandComponent`, and the client and the server both call it.
`kProtocolVersion` stays 1 until a build ships.

- **Chose the actions as bits over the two directions as floats.** 1 byte against 16 or more; `net`
  cannot name `MATH::Vec3`; and the server rebuilds each direction, so a client cannot send a vector
  longer than 1. A gamepad stick, with more than 8 directions, would make floats worth it.
- **Chose actions over keys,** so a rebound key leaves the wire alone.
- **Chose a `U32` sequence over a `U16`,** because a `U16` wraps after about 18 minutes at 60 a
  second, and the "newer than" check would need wrap-around math.
- **The aim bits go in now,** because WASD and the arrows fill the byte, and E7 needs no layout
  change. `ShootSystem` fires from the aim direction, so 8 bits last through E7. A ninth action widens
  `heldActions` to `U16`.
- E4.10 may turn the message into a list, if it repeats the last few inputs in each packet.

### E4.8. The client sends its command

A free function `HeldActionsFromInput(const InputState&)` in `game` builds the bits.
`PlayerCommandSystem` becomes `LocalPlayerCommandSystem`, so the name stays true when a controller
writes the command too. It calls `HeldActionsFromInput` and then `CommandFromHeldActions`, so the
local Mario and the server's player build the same command. A new client system, `SendInputNetMessageSystem`, runs in Fixed: each
step it builds the bits, adds 1 to its sequence, and sends an `InputNetMessage` with
`NetSendMode::Unreliable`. The sequence starts at 1, so the server can read 0 as "nothing applied",
and lives in the system, one per World. The sender ignores `Send`'s `false` before the connection is
up.

- **Chose one send per fixed step over one per frame,** so each server tick gets one input, which
  E4.10's buffer needs. A frame with two steps sends twice, with the same keys and two sequence
  numbers. A frame with no step sends nothing.
- **Chose reading `InputState` in the sender over reading `LocalPlayerCommandSystem`'s result,** because
  Update runs after Fixed, so the sender would get last frame's keys. STATE.md rule 8 allows held
  keys in Fixed.
- **Chose sending from Connected over waiting for the Welcome,** because the server drops input from
  a connection with no player, and no other E4 code reads the Welcome's name. Storing it waits for
  its first reader (E5's notes, "Which Mario is the client's own").
- The local Mario still moves from the local command until E4.11 and E5 settle who draws what.

### E4.9. The server applies input

The scene inserts `NetMessageInbox<InputNetMessage>` on the server. `ServerNetMessageReceiveSystem`
clears it with the other inbox and pushes each parsed `Input` into it. Each network player gets an
`InputSequenceComponent { uint32 lastApplied }`, 0 when `AuthorizeAndCreatePlayerEntitiesSystem`
spawns it. A new `PlayerCommandFromClientSystem` runs in Fixed after `AuthorizeAndCreatePlayerEntities`
and before `PlayerMove`. For each player, it takes the newest input from its own connection
(`OwningConnectionComponent::connectionEntity` against `FromBits(entry.userData)`) that is newer than
`lastApplied`, and writes `CommandFromHeldActions(heldActions)` into its `PlayerCommandComponent`. A
player with no new input keeps its last command. It logs "[Server] player 26:1 moves (x, z)" only
when a command changes.

`PlayerCommandComponent` now has two writers, one per side, and its readers (`PlayerMoveSystem`,
`ShootSystem`) do not change: `LocalPlayerCommandSystem` on the client's `LocalPlayerTag` Mario, and
`PlayerCommandFromClientSystem` on the server's `OwningConnectionComponent` Marios. No system writes
commands from the server: a snapshot carries results, not commands. Swapping commands is for
lockstep and rollback games, where every machine runs the whole simulation.

- **Chose the sequence on the player over the connection entity,** because the one reader writes the
  player's command in the same row, and E4.10's buffer feeds that player's movement. A respawned
  player starts at 0 and accepts the next input. Input tracked with no player alive, such as a
  respawn timer or a spectator, would move it to the connection entity.
- **Chose a loop over players, then entries, over a sender-to-player lookup,** because 8 players
  times about 8 entries a tick is 64 compares.
- **Chose `FromClient` in the name over "Network",** as bevy_replicon 0.45.9's server reads
  `FromClient<M>` ([docs](https://docs.rs/bevy_replicon/latest/bevy_replicon/)). "Network" does not
  say the direction.
- Two inputs from one client in one tick: E4.9 applies only the newest, and drops the older. E4.10's
  buffer fixes it.
- Input sent before the player exists is dropped with no extra code. A player spawned this tick is
  still reserved until playback, so the query misses it too.

### E4.10. Lost inputs

E4 builds nothing here. E4.9's "a player with no new input keeps its last command" is the loss
handling. Input is held state, so a lost input matters only on a tick where the keys changed, and the
next input, 16 ms later, carries the same new keys: a loss costs at most one tick in the old
direction.

- **Chose no buffer and no repeats over E2's plan.** E2's talk planned a buffer of unsimulated inputs
  (transcript lines 674 to 689) and repeating every input since the server's last acknowledgment
  (lines 728 to 746). A buffer plays bunched inputs one per tick, but bunched held inputs are almost
  always the same keys, and the buffer adds its depth in latency. Repeats save the same one tick.
  Both suit prediction, where the server must run every client tick once and in order.
- **What flips it.** E8 at 5% fake loss showing player movement stutter from lost inputs: build fixed
  repeats first (each message carries the last 3 inputs), which need no acknowledgment. Or an action
  that lasts one tick, such as a pressed fire or a dash, where a lost press is a lost action. E7
  fires from the held aim direction, so it does not flip it.
- **With prediction,** the buffer and the repeats until acknowledged become required. E4.7's message
  becomes a list, and E4.9's "apply the newest" becomes "queue each new input, run one per tick".
  Nothing else in E4 changes: the `U32` sequence becomes the tick the client replays from.

### E4.11. Spawning by role

`SpawnEntities` reads `NetworkSettings.role`, and the server skips `SpawnPlayer`: nothing drives
that Mario, because the server never runs Update, and E5 would send it as a ghost player. Offline
and the client keep it. Every role spawns the scenery and the boss. A `kPlayerSpawn` constant in
`BossFightScene.cpp` (`0, kFloorTop - kPlayerMeshBottom, 5`) goes to both spawns, passed to
`AuthorizeAndCreatePlayerEntitiesSystem`'s constructor as `kMaxPlayers` goes to
`GNSServerConnectionEventSystem`, so network players stop spawning at `y = 0`. Network players also
get E4.9's `InputSequenceComponent`, and still no gun and no renderable. `ClampToArenaSystem`
queries `TransformComponent` and `PlayerCommandComponent`, so it already keeps them in the arena.

- **Chose keeping the client's local Mario until E5 over removing it now,** so a client can play and
  watch the server's log follow it. Nothing ties the two Marios together. E5 replaces the client's
  Mario and boss with `RemoteTag` copies.
- **Chose spawning the scenery on the server over skipping it,** because it costs a few entities and
  no draw, and the clamp uses constants, not the walls.
- **No gun on network players,** because E7 decides how shooting crosses the network. The aim bits
  already arrive.
- **A trap for later:** R runs `world.Clear()` and `SpawnEntities()`. The server never runs Update,
  so it is safe today, but a server-side restart, such as after the boss dies, would wipe the
  connection entities. It must clear only the fight.

### E4.12. The checks

- **`MessageTests`,** all four configurations: `InputNetMessage{0x01020304, 0b1001'0001}` writes
  exactly 6 bytes (type 5, the sequence in the existing byte order, the actions byte) and reads back
  the same; 5 bytes and 7 bytes both read as nothing.
- **`CommandFromHeldActions`,** in the test target that already compiles `game` code: 0 gives zero
  move and aim; `MoveUp` gives (0, 0, -1); `MoveUp|MoveRight` has length 1 with x > 0 and z < 0;
  `MoveUp|MoveDown` cancels to zero; an aim bit alone leaves the move zero.
- **`NetTests`,** x64: after A and B join, a real `Input{1, MoveRight}` from A moves A's command to
  +x and leaves B's zero. With a filled inbox and no GNS: 3 after 5 is dropped; 5 twice applies
  once; 3 and 4 in one tick apply 4. Input from a connection with no player writes nothing, and a
  late input after A leaves is dropped by the sorter.
- **`scripts/check-input.ps1`:** a headless server, an idle client B, and client A holding D for 1 s
  through `run-game.ps1`'s key script. The server log shows `player <A> moves` and never
  `player <B> moves`. It takes focus, so Claude asks before each run.
- The usual task check: `run-tests.bat` in all four configurations, `check-includes.ps1` clean,
  `run-game.ps1 -Server -Scene 4 -Ticks 600` with 0 warnings and 0 leaked blocks, and
  `check-join.ps1` 17 of 17.

- **Chose a filled inbox for the sequence checks over real sends,** because it gives the exact order
  every run, and loopback almost never drops or reorders. One real send covers the whole path.
- **Chose one driven client and one idle over driving both,** because an idle B that never moves
  proves "its own client's keys" with half the key sending.

### What was built

Built 2026-11-27 to 2026-12-01, E4.1 to E4.5 so far. The E4.4 and E4.5 task sections and their entries
here use the names from before the recap renames, which the last entry lists.

- **E4.1.** `ServerApplication::Run` opens and closes a profiler frame each tick. A
  "[Server]: Network" span covers the GNS poll and the queue append.
- **E4.2.** `Query::Count()` in `include/ecs/Query.h`.
- **E4.3.** `World::ReserveEntity`, `CreateReserved` and `ReleaseReserved`, `kReservedArchetype` and
  `IsEntitySlotAlive` in `include/ecs/EntitySlot.h`, and `CommandBuffer(World&)`. Changes from the
  task:
  - **`CreateReserved` over `SpawnAt`,** because the engine says "create" everywhere. It still
    differs from `CreateEntity`, because it makes no handle, and an overload would match
    `World::CreateEntity`'s template with `Entity` as a component.
  - **`ReleaseReserved` checks the index range and the version, and counts no destroy.** Without the
    version check, a buffer cleared after `World::Clear` would release a slot that a new create had
    reserved since. The reservation was never counted as created, so counting a destroy would throw
    the two counters out of balance.
  - **`Playback` empties its vectors directly, not through `Clear()`,** because every create has
    played by then, so `Clear()` would walk the commands to release nothing.
- **E4.4.** `ConnectionComponent`, `AuthorizedConnectionTag` and `OwningConnectionComponent` in
  `game/Components.h`, `NET::ServerEntity` in `net/ServerEntity.h`, `ToBits` and `FromBits` in
  `ecs/Entity.h`, `ServerSocket::SetUserData` and `GetUserData`, and `ReceivedMessage::userData`.
  `AcceptClientsSystem(world, maxPlayers)` with `kMaxPlayers` 8 in `BossFightScene.cpp`.
  `ClientTable` and `net/Components.h` are gone. Changes from the task:
  - **`Leave` reads `GetUserData` before `Close`, not the event's user data,** for the stale copy
    described under E4.4.
  - **`ServerReceiveSystem` does the join until E4.5 splits it out.** It finds the sender with
    `FromBits(message.userData)`, and keeps a `joinedThisRun` list, because the
    `AuthorizedConnectionTag` lands only at playback. A second Hello in the same tick is dropped.
  - **Logs name entities as `index:version`,** as in "[Server] connection 25:1 joined as player
    26:1". `CloseClients` closes with "Server shutting down", and a full server with "Server full".
- **E4.5.** `NET::Inbox<Message>` in `net/Inbox.h`: a vector of entries, each with the sender's user
  data as an `int64`, the GNS connection number and the parsed message. `ServerReceiveSystem` only
  sorts now, and `ClientJoinSystem` does the join. The scene inserts `Inbox<HelloMessage>`, and adds
  its network systems before every other system, so Fixed runs `AcceptClients`, `ServerReceive`,
  `ClientJoin`, then `FigureEightPath` and `PlayerMove`. Changes from the task:
  - **The sender is the raw `int64`, not an `Entity`,** because `net` may not include `ecs`, and
    E5's client inbox has the server as its sender, which is no entity. Each reader calls
    `FromBits`.
  - **The sorter parses each message, and drops one it cannot read** with "dropped a message", so
    the connection stays open. Before, a Hello that failed to parse was closed as a wrong version.
    Now only a Hello that parses with another version is closed, by `ClientJoinSystem`.
  - **The sorter clears every inbox at the start of its run,** not the readers, so a disabled reader
    never sees last tick's messages.
- **Recap renames, 2026-12-01.** Vakarian renamed the network code after his recap, so each name says
  which id or job it means. No behaviour changed except the wire order.

  | before | after |
  |---|---|
  | `net/Messages.h`, `.cpp` | `net/NetMessages.h`, `.cpp` |
  | `net/ReceivedMessage.h`, `ReceivedMessage` | `ReceivedNetMessage`, inside `NetMessages.h` |
  | `net/Inbox.h`, `Inbox<Message>`, `Entry` | `net/NetMessageInbox.h`, `NetMessageInbox<NetMessageT>`, `InboxEntry` |
  | `HelloMessage`, `MessageType::Hello` | `RequestConnectionNetMessage`, `NetMessageType::RequestConnection` |
  | `WelcomeMessage`, `PlayerJoinedMessage`, `PlayerLeftMessage` | `WelcomeNetMessage`, `PlayerJoinedNetMessage`, `PlayerLeftNetMessage` |
  | `Write(...)`, `ReadHello` and the other readers | `WriteNetMessage(...)`, `ReadRequestConnectionNetMessage` and the others, plus `ReadNetMessage<T>` |
  | `AcceptClientsSystem` | `GNSServerConnectionEventSystem` |
  | `ServerReceiveSystem` | `ServerNetMessageReceiveSystem` |
  | `ClientJoinSystem` | `AuthorizeAndCreatePlayerEntitiesSystem` |
  | `ClientReceiveSystem` | `GNSClientConnectionEventSystem` |
  | the GNS handle, `connection` | `gnsConnectionHandle`, in `ConnectionComponent`, `ConnectionEvent`, `ReceivedNetMessage`, `InboxEntry` and every `ServerSocket` parameter |
  | `OwningConnectionComponent::connection` | `OwningConnectionComponent::connectionEntity` |
  | `ClientConnection::GetConnection` | `ClientConnection::GetServerConnectionHandle` |
  | `kInvalidArchetype` | `kFreeSlotArchetype` |

  - **`ServerEntity` goes on the wire version first, then index,** the same order `ToBits` packs
    them, so the bytes match `WriteU64(ToBits(entity))`.
  - **`GNSClientConnectionEventSystem` still receives the client's messages.** Its comment says so.
    `ClientNetMessageReceiveSystem` exists as an empty placeholder for E5's client split.
- **E4.6.** `NET::NetSendMode { Reliable, Unreliable }` in `NetMessages.h`, and a required mode on
  `ServerSocket::Send` and `ClientConnection::Send`. Every existing call passes `Reliable`. Changes
  from the task:
  - **A ternary picks the GNS flag, not a `switch`.** Vakarian kept it for two modes. A third mode
    needs a `switch`, or it falls into `UnreliableNoNagle` with no compiler warning.
- **E4.7.** `NetMessageType::Input = 5`, `InputNetMessage`, the eight `kInput...` bits, their writer
  and reader, and the `ReadNetMessage<T>` branch in `net/NetMessages`. `PeekMessageType`'s upper
  bound moved to `Input`. `CommandFromHeldActions` in `game/PlayerCommand.h` and `.cpp`, tested in
  `PhysicsTests` beside `FigureEightPath`. Changes from the task:
  - **`CommandFromHeldActions` reads the named `NET::kInput...` constants, not raw shifts.** The
    first build used shifts and skipped `1 << 2`, so every later action read its neighbour's bit.
- **E4.8.** `HeldActionsFromInput` in `game/HeldActions.h` and `.cpp`. `PlayerCommandSystem` is now
  `LocalPlayerCommandSystem`, and builds its command through `HeldActionsFromInput` and
  `CommandFromHeldActions`. `SendInputNetMessageSystem` runs in the client's Fixed phase and sends one
  `InputNetMessage` a step, unreliably, with `nextSequence` starting at 1. Changes from the task:
  - **`HeldActionsFromInput` has its own file, not `PlayerCommand.cpp`,** because `InputState.h`
    includes `SDL_scancode.h`, and `PhysicsTests` builds `PlayerCommand.cpp` on Win32 with no SDL.
  - **The sequence stays a member of the system,** as Bevy 0.20.1's `Local<T>` keeps "a
    system-private value of T that persists across system calls"
    ([docs](https://docs.rs/bevy/latest/bevy/ecs/system/struct.Local.html)). ECS.md lets a system
    own its state, and bans only state shared across rows. A component on the local Mario would
    reset to 1 when R respawns it, and the server would drop every input until the count caught up
    with `lastApplied`. A second reader, such as prediction's input history, moves it to a resource.
- **E4.9.** `InputSequenceComponent` in `game/Components.h`, added to each network player at spawn.
  The scene inserts `NetMessageInbox<InputNetMessage>` on the server. `ServerNetMessageReceiveSystem`
  clears and fills it, and `PlayerCommandFromClientSystem` runs in Fixed after
  `AuthorizeAndCreatePlayerEntities`. Changes from the task:
  - **The sorter checks for an empty optional first, then switches on `*type`, with no `default:`.**
    A `switch` on the `std::optional` itself compared a `bool` with each case, so every known type
    matched `RequestConnection` (1), and no input reached its inbox. Clang flagged it as
    `switch-bool`. With no `default:`, a new message type with no case gets a compiler warning.
  - **The move log compares the floats exactly, with no epsilon,** because both values come from
    `CommandFromHeldActions` on 8 bits: 9 possible directions, the same bits each time, and at least
    0.29 apart when they differ.
- **E4.11.** `kPlayerSpawn` in `BossFightScene.cpp` goes to `SpawnPlayer` and to
  `AuthorizeAndCreatePlayerEntitiesSystem(world, playerSpawn)`, so network players spawn on the floor.
  `SpawnEntities` skips `SpawnPlayer` on the server. The system's writes mask now lists
  `InputSequenceComponent`.
- **E4.12.** `scripts/check-input.ps1`, and its section in tools/build-and-test.md. Changes from the
  task:
  - **The script carries its own small key sender, and does not drive clients through
    `run-game.ps1`,** because `run-game.ps1` starts one game with no client arguments. It keeps only
    focus and one scancode.
  - **It sends keys only after checking that A's window holds focus,** so a lost focus fails the
    check instead of typing D into another window, as a run did on 2026-11-14.
  - **It also checks that A's player stops,** `moves (0, 0)` after D is released, which proves the
    input that changes back arrives too.

### What was checked

x64 Debug, 0 warnings. After each task, `run-tests.bat` passed in all four configurations.

- **E4.1.** `run-game.ps1 -Server -Scene 4 -Ticks 600`: 600 frames, average 16.632 ms, 60.1 fps, 0
  leaked blocks.
- **E4.2.** `EcsTests` 391 checks: a count in an empty World, across two archetypes, and after a
  destroy plays back.
- **E4.3.** `EcsTests` 402 checks, with 11 new: a reserved handle not alive before playback and alive
  after; a handle stored in a component naming the right entity; `Clear()` returning the slot with a
  new version; a create and a destroy in one pass leaving nothing; and a buffer cleared after
  `World::Clear` leaving a newer entity in the same slot alone. `run-game.ps1 -Server -Scene 4 -Ticks
  600` at 60.1 fps with 0 leaked blocks. `run-game.ps1 -Scene 4` with 6 s of shooting and moving: 57
  entities created, 30 destroyed, 0 asserts, 0 leaked blocks.
- **E4.3, `EcsBench`, x64 Release,** `bin\x64\Release\EcsBench.exe`, the mean of runs 2 to 4, arena and
  16 KB chunks: `CullAndRespawn` 0.021 ms a frame at 10,000 entities and 0.274 ms at 100,000, against
  the prototype's 0.23 to 0.26 ms. `Playback` 0.399 ms at 100,000. The old build was not run beside
  it.
- **E4.4.** `EcsTests` 406 checks, with 4 new for `ToBits` and `FromBits`, `-1` included.
  `MessageTests` 29, with each message carrying `{index, version}`. `NetTests` 31, rewritten for
  connection entities with a cap of 2: names read from each Welcome, a second Hello in one tick
  spawning one player, and a third client turned away with "Server full". `check-includes.ps1`
  clean over 209 files. `run-game.ps1 -Server -Scene 4 -Ticks 600` at 60.1 fps with 0 leaked blocks.
  `check-join.ps1` 17 of 17: 3 joins and 2 leaves, A welcomed as 26:1 and B as 28:1, C told
  "Server shutting down" 0.0 s after the server's exit. The tests found one bug before it shipped:
  `Write(PlayerJoinedMessage)` wrote the Welcome type byte.
- **E4.5.** `NetTests` 31 of 31 with `ClientJoinSystem` and the inbox added and no check changed, as
  the plan expected. `check-includes.ps1` clean over 212 files, `Inbox.h` in the GNS-free list.
  `run-game.ps1 -Server -Scene 4 -Ticks 600` at 60.1 fps with 0 asserts and 0 leaked blocks;
  `ClientJoin` averages 0.001 ms a tick. `check-join.ps1` 17 of 17.
- **Recap renames.** `run-tests.bat` passed in x64 Release and Win32 Release, with no check added:
  `MessageTests` 29 of 29, with Welcome and PlayerJoined now expecting the version bytes first, and
  `NetTests` 31 of 31. `check-includes.ps1` clean over 213 files, with `NetMessages` and
  `NetMessageInbox.h` in the GNS-free list.
- **E4.6.** `run-tests.bat` passed in all four configurations with no check added: `NetTests` 31 of
  31, its three `Send` calls passing `Reliable`. `check-includes.ps1` clean over 213 files.
  `check-join.ps1` 17 of 17.
- **E4.7.** `run-tests.bat` passed in all four configurations. `MessageTests` 36, with 7 new: the
  bytes `05 01 02 03 04 91`, the read-back directly and through `ReadNetMessage<InputNetMessage>`,
  5 and 7 bytes refused, Input bytes refused as a RequestConnection, and `PeekMessageType` knowing
  types 1 to 5 and refusing 6. `PhysicsTests` 251, with 16 new for `CommandFromHeldActions`: each
  bit alone, each half leaving the other zero, the two diagonals at length 1, opposite bits
  cancelling, and all eight bits giving zero. The tests found one bug before it shipped: moving right
  read `kInputAimRight`. `check-includes.ps1` clean over 215 files.
- **E4.8.** x64 Debug with 0 warnings, and `run-tests.bat` passed in all four configurations with no
  check added. `check-includes.ps1` clean over 219 files. The review found two bugs before they
  shipped: the sender was added to Update, and `nextSequence` never grew. `check-join.ps1` 17 of 17,
  with 4,454 "dropped a message" lines in the server log: the inputs arrive, and the sorter drops
  them until E4.9 adds their inbox. The offline `run-game.ps1 -Scene 4` run holding D hung before its
  first step and took no screenshot. Closed by hand, the game showed 0 warnings, 0 errors, 0 asserts
  and 0 leaked blocks, but the run does not prove the local Mario moves. Vakarian then played it by
  hand, and the local Mario moved.
- **E4.9.** x64 Debug with 0 warnings, and `run-tests.bat` passed in all four configurations.
  `NetTests` 46, with 15 new. Over loopback, A's real `Input{1, MoveRight}` makes the server log
  "player A moves (1, 0)", sets A's command to +x and `lastApplied` to 1, leaves B's command zero,
  and drops nothing. With a filled inbox and no GNS: 5 applies; 3 after it and a repeated 5 drop; 6
  twice in one tick applies once; 8 then 7 in one tick applies 8; an input from a connection with no
  player writes nothing; an empty tick keeps the command; a newer input with the same direction
  applies and logs nothing. `check-includes.ps1` clean over 221 files. `check-join.ps1` 17 of 17,
  with 0 "dropped a message" lines, down from E4.8's 4,454. `run-game.ps1 -Server -Scene 4 -Ticks
  600` with 0 warnings, 0 asserts and 0 leaked blocks.
- **E4.11.** `run-tests.bat` passed in all four configurations. `NetTests` 47, with 1 new: A's player
  spawns at the test's `(0, 1, 5)`. `check-includes.ps1` clean over 221 files. `run-game.ps1 -Server
  -Scene 4 -Ticks 600` with 0 warnings and 0 leaked blocks, and world allocations down from 29 to 23
  without the offline Mario. `check-join.ps1` 17 of 17.
- **E4.12.** `check-input.ps1` 13 of 13 on its first run: B welcomed as 25:1 and A as 27:1, the
  server logged "player 27:1 moves (1, 0)" and then "moves (0, 0)", nothing for 25:1, 0 dropped
  messages, and 0 leaked blocks and 0 warnings in all three processes. This is the epic's "done
  when": the server logs each player moving from its own client's keys.

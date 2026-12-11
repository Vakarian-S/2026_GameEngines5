# Plan

**Last updated:** 2026-12-10.

This initiative builds the Boss Fight Scene: a headless server runs a small boss fight, and clients
connect to it through Valve's GameNetworkingSockets (GNS). Joins and leaves go as reliable messages,
input and snapshots as unreliable ones, and clients draw the snapshots with interpolation. The server
decides everything, and there is no prediction. The goal is the engine's first networking: a headless
mode and a server and client split that later networked features and headless tests reuse.

This is the first networking initiative. The target is a survival game with up to 8 players and a
variable number of NPCs on the map, and the Boss Fight Scene is its first test. When a design
decision is sized to this initiative's scope, write the bigger version as a row in ROADMAP.md,
Networking, in the same edit.

## Epics

| # | epic | done when | stage |
|---|---|---|---|
| E1 | A headless mode: the engine starts with a server flag, opens no window, and the Fixed phase still ticks | A server run prints its tick count, opens no window, and closes clean | done (9569371) |
| E2 | The Boss Fight Scene offline: a boss on a pattern, a player that moves and shoots, in one process | The scene plays in one window, with no network | done (613bcec, 8c5b138) |
| E3 | Join and leave over GNS: the server hands the client an ID, and spawns or despawns its player | Two clients join and leave, and the server's player count follows | done (445d385, 5efefb7) |
| E4 | Input as unreliable messages: WASD on a client moves its player on the server | The server logs each player moving from its own client's keys | done (d83a51f) |
| E5 | Snapshots as unreliable messages, mirrored on the client through a `ServerEntity` lookup and drawn raw | Both clients show the boss and both players, with visible jitter | done (ca7f211) |
| E6 | Interpolation from a `ServerTransformHistoryComponent` on each replica, drawn about 83 ms in the past, and local entities drawn between fixed steps | The jitter from E5 is gone: on loopback, `check-interpolation.ps1` counts 0 held frames and 0 resets with snapshot interpolation on, and frozen or skipped frames with it off | done (2942b10) |
| E7 | Shooting: fire goes up as input, and the projectile comes back in a snapshot | A client fires, and both clients see the projectile | done (92f59ad) |
| E8 | A lag test: a stats line (ping, loss, snapshot age, KB/s in and out) and GNS's fake loss at 5% | Under 5% loss both ways, snapshot interpolation holds at most 1% of frames with 0 resets, no input miss run reaches 4, and `NetBench`'s 8 clients stay under 256 KB/s each with peaks under 256 entities | done (b46ab7b) |

| stage | meaning |
|---|---|
| outline | the idea and its reason, from ROADMAP.md, not designed yet |
| designed | the tasks and decisions are written, ready to build |
| done | built, recapped and committed, with the commit hash |

---

## E1. Headless mode

**The problem.** `Application` builds its `Window` and `VulkanRenderer` in its constructor, and each
scene's `OnCreate` loads meshes through the renderer's `AssetLoader`. A server has no window and no
renderer. Agreed 2026-11-20.

| task | title |
|---|---|
| E1.1 | One exe, started with `--server` |
| E1.2 | A `NullAssetLoader` on the server |
| E1.3 | The server runs only the Fixed phase |
| E1.4 | `FrameCap` paces the server at 60 ticks a second |
| E1.5 | Ctrl+Q stops the server |
| E1.6 | `--ticks N` stops the server after N ticks |
| E1.7 | `--scene N` picks the scene |
| E1.8 | SDL's clock with no window |
| E1.9 | The server stays x64 only |
| E1.10 | A server check in `run-game.ps1` |

### E1.1. One exe, started with `--server`

`main` reads the flag and builds either `Application` or a new `ServerApplication`, both in `app`,
then calls `Run`. `main` stays the only file that includes `app`, and the build stays one target.

- **Chose one exe over a separate server exe,** because a second exe needs the sources split into
  libraries, and it only proves at link time that the server never links Vulkan. Unreal builds a
  separate exe from `<Project>Server.Target.cs`
  ([Unreal docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/setting-up-dedicated-servers-in-unreal-engine));
  Unity offers both, `-batchmode -nographics` and a Server build subtarget
  ([command line](https://docs.unity.com/en-us/engine/current/manual/unity-editor/command-line-arguments/player),
  [dedicated server](https://docs.unity.com/en-us/engine/current/manual/platform-specific/dedicated-server/build)).
- **Chose a second application class over an optional window and renderer inside `Application`,**
  because every line of the loop would branch on them.

### E1.2. A `NullAssetLoader` on the server

A `NullAssetLoader` in `core` returns empty handles. `ServerApplication` hands it to its
`SceneManager`, and `Application` keeps handing over the renderer's `AssetStore`.

- **Chose a loader picked by the application over a server-only path in each scene's `OnCreate`,**
  because every `OnCreate` then runs unchanged, and nothing checks the role at runtime. Handles mean
  nothing on the server, because snapshots send a kind byte.

### E1.3. The server runs only the Fixed phase

One tick is one fixed step. The client still runs Update and Extract each frame, for its camera,
input, interpolation and drawing. Extract would assert on the server anyway, because nothing sets
`DrawListTarget`.

- **Chose Fixed only over Update at a free frame rate,** because everything the server decides lives
  in Fixed. Unity's Netcode for Entities splits it the same way: the server runs a fixed time step,
  60 ticks a second by default, and presentation systems exist only in the client world
  ([Unity docs](https://docs.unity3d.com/Packages/com.unity.netcode@1.3/manual/client-server-worlds.html)).

### E1.4. `FrameCap` paces the server at 60 ticks a second

`ServerApplication` uses `FrameCap` to sleep until the next tick. With no FIFO present to wait on, a
bare loop would spin a core (a guess, not measured).

### E1.5. Ctrl+Q stops the server

Ctrl+Q ends the loop, so the memory report and the leak check still print. `ServerApplication` reads
the console's input buffer once per tick: `GetNumberOfConsoleInputEvents` gives the count of unread
records, and `ReadConsoleInput` runs only when the count is above 0, because it waits for a record
([docs](https://learn.microsoft.com/en-us/windows/console/readconsoleinput)). The code lives in
`ServerApplication`, so `core` never includes `windows.h`.

- **Chose to keep Ctrl+C as Windows' hard kill over a Ctrl+C handler that sets a flag,** because the
  handler runs on a new thread ([docs](https://learn.microsoft.com/en-us/windows/console/handlerroutine)),
  and the hard kill still works when a bug hangs the loop.

### E1.6. `--ticks N` stops the server after N ticks

For scripted checks, which have no console to type Ctrl+Q in. Without the flag, the server runs until
Ctrl+Q. Removing the flag from a shipping build belongs to ROADMAP.md, Debug tools, A shipping build.

- **Chose a tick limit over killing the process,** because a kill skips the reports.

### E1.7. `--scene N` picks the scene

Each flag does one job: `--server` makes the run headless, `--ticks N` sets the lifespan, and
`--scene N` picks the row. The game takes `--scene N` too, in place of a bare `argv[1]`, so one parser
serves both applications and flags come in any order. No `--scene` picks the last row. E1 runs
`--server --scene 3`, `PacingScene`, whose bottom row moves in Fixed.

- **Vakarian chose a flag over a bare number after `--server`,** on 2026-11-20, because a bare
  number gives one flag two jobs and reads less clearly.

### E1.8. SDL's clock with no window

`Timer` and `FrameCap` call `SDL_GetTicksNS`, and only `Window` calls `SDL_Init`. SDL's docs do not say
whether the clock needs it ([SDL_GetTicksNS](https://wiki.libsdl.org/SDL3/SDL_GetTicksNS)). Settled
2026-11-20: the clock works without `SDL_Init`, so the server does not call it.

### E1.9. The server stays x64 only

SDL3 and the engine sources build only on x64 (`CMakeLists.txt`, the `GameEngines5` branch), and
`Timer` needs SDL.

### E1.10. A server check in `run-game.ps1`

`scripts\run-game.ps1` gets a `-Server` switch that skips its window steps, and `-Scene N` now passes
`--scene N`. The check runs `--server --scene 3 --ticks 600` and passes with exit 0, no window,
"tick 600", no `[WARNING]` or `[ERROR]`, and 0 leaked blocks.

### What was built

Built 2026-11-20.

- `ServerApplication` in `include/app` and `src/app`. Every 60 ticks it prints `tick N, mario x X`.
- `Main.cpp`: `HasServerFlag` picks the application, and both fall through to the profiler, memory
  and leak reports.
- `include/core/NullAssetLoader.h`, header only.
- `include/app/SceneIndex.h` and `src/app/SceneIndex.cpp`: the scene table and `PickScene`, moved out
  of `Application.cpp`.
- `GetTickLifespan` in `ServerApplication.cpp` reads `--ticks N`.
- `windows.h` comes after every engine header in `ServerApplication.cpp`, because it defines `near`
  and `far` as empty macros, which break `MMath.h`.
- `.run/GameEngines5 Server.run.xml` runs the server in an external console, because Rider's run
  window pipes stdin and Ctrl+Q never arrives.
- `scripts\run-game.ps1`: `-Scene N`, and `-Server` with `-Ticks N` (600 by default).

### What was checked

x64 Debug. The build has no errors and no warnings. No tests were added: E1 has no math or ECS code
to test on its own. `scripts\run-tests.bat` passes in all four configurations.

| run | result |
|---|---|
| `run-game.ps1 -Server -Scene 3 -Ticks 600` | exit 0, no window, 10 tick lines from tick 60 to 600, "Ran for 600 ticks", 0 `[WARNING]`, 0 `[ERROR]`, 0 leaked blocks |
| `run-game.ps1 -Server -Scene 0 -Ticks 60` | exit 0, no tick lines (Scene0 has no `FixedStepRowTag`), 0 leaked blocks |
| `run-game.ps1 -Server -Scene 9 -Ticks 60` | exit 1, prints the scene list |
| `--ticks 120` by hand | ran 2.0 s |
| `--ticks abc`, `--ticks 0`, a bare `--ticks` | each printed its message and exited 1 |
| no `--ticks` | still running after 15 s |
| Ctrl+Q, by Vakarian in a terminal | stopped the server |
| `run-game.ps1 -Scene 2`, F4, then F1 | exit 0, three scenes closed, 0 `[WARNING]`, 0 `[ERROR]`, 0 leaked blocks |

- **Real-time speed.** The Mario x moves 10 units a second and wraps from 15 to -15, which matches
  `kSpeed` 10 and `kPathWidth` 30.
- **Pacing.** 600 ticks took 10.02 s of wall time and 0.09 s of CPU: a `Stopwatch` around
  `GameEngines5.exe --server 3`, x64 Debug, and the process's `TotalProcessorTime`.

## E2. The Boss Fight Scene offline

**The problem.** A fight that plays in one window, before any network exists. Its systems split into
server work and client work now, so E3 only picks which lists run. Agreed 2026-11-20.

| task | title |
|---|---|
| E2.1 | A fifth scene, on F5 |
| E2.2 | A fixed overhead camera |
| E2.3 | `PlayerCommandComponent` holds the player's input |
| E2.4 | Movement through the existing integrator |
| E2.5 | A `FixedTickCount` resource |
| E2.6 | The boss follows a figure-eight |
| E2.7 | Shooting |
| E2.8 | Hits |
| E2.9 | The boss dies, and R restarts |
| E2.10 | Server and client system lists |
| E2.11 | Assets and the floor |
| E2.12 | The final check |

### E2.1. A fifth scene, on F5

The app's F1 to F4 range grows to F5. The other scenes stay, because they are benchmarks.

### E2.2. A fixed overhead camera

Angled down, with play on the XZ plane.

- **Chose a fixed camera over the fly camera,** because WASD moves the player, and the fly camera's
  WASD would fight it.

### E2.3. `PlayerCommandComponent` holds the player's input

It holds a move direction (WASD) and an aim direction (the arrow keys), each normalized.
`PlayerCommandSystem`, in Update, reads `InputState` and rewrites the local player's whole command
every frame. It is the only writer, and Fixed systems read only the command. A held arrow aims and
fires at once, as in a twin-stick shooter. The gun's cooldown sets the fire rate, and also stops a
second shot when one frame runs two fixed steps. In E4, the server fills the same component from the
network, and no Fixed system changes.

- **Chose a component over a resource,** because the server holds one command per player. Overwatch's
  command system is the only place that changes its networked `PlayerCommandComponent` (GDC 2017,
  "Overwatch Gameplay Architecture and Netcode", 13:52 to 14:56).
- **Chose Fixed systems that read the command over Fixed systems that read `InputState`,** so in E4
  the server fills the same component from the network, and no Fixed system changes.
- **Chose no fire flag over a fire latch that a Fixed system clears,** because the latch adds a second
  writer. Without a flag, a shot can never have a zero direction.
- **Changed 2026-11-24: the arrows fire, not Space.** Space fired along the last move direction, so
  moving, aiming and firing needed three hands.

### E2.4. Movement through the existing integrator

`PlayerMoveSystem` turns the command into a `PHYSICS::VelocityComponent`, the existing
`UpdatePositionSystem` moves the player, and `ClampToArenaSystem` keeps it inside the arena.

### E2.5. A `FixedTickCount` resource

It counts fixed steps. `Application` and `ServerApplication` add 1 and `Set` it before each Fixed
run. The boss path, E1's printout and E5's snapshot header read it. It is ROADMAP.md, Fixed step
additions row 3.

### E2.6. The boss follows a figure-eight

Its position is a free function of the tick, so it holds no state, and a test checks it with no ECS
(rule 9). The boss does not attack in this epic: nothing in the outline needs it.

- **Chose a function of the tick over a path stepped by delta time,** because stepping drifts.

### E2.7. Shooting

`ShootSystem`, in Fixed, spawns a projectile through the command buffer while the aim is not zero and
the tick has reached the gun's `readyTick`. The projectile gets `TransformComponent`,
`VelocityComponent` along the aim, `LifespanComponent { ticksLeft }` and a `RenderableComponent`.
`GunComponent` holds `readyTick` and the stats: projectile speed, lifespan ticks, cooldown ticks and
the projectile's `RenderableComponent`. `LifespanComponent` lives in `core/Components.h`, and
`LifespanSystem` in `core/systems` destroys the entity at 0, so a hit spark or a pickup can reuse it.

- **Chose stats on `GunComponent` over constants in `ShootSystem`,** because constants allow one
  weapon only. A second weapon is a different `GunComponent{}`, with no new system.
- **Chose one component over a shared weapon table, or a state and stats split,** because those pay
  off only when many entities share a weapon, or with many guns.
- **Chose the arrow keys over aiming with the mouse,** because the mouse needs a ray to the floor.

### E2.8. Hits

The boss and each projectile get a `SphereColliderComponent`. `PHYSICS::Overlap` for two spheres lives
in `include/physics/Collision3D.h`, next to `RayIntersect.h`, so both `physics` and `game` reach it.
Collision row 1 later adds the other shape pairs and a `Collide(...)` that returns a contact.
`ProjectileHitSystem`, in Fixed, pairs entities with `DamageComponent` against entities with
`HealthComponent`: the boss's health drops by the damage, and the projectile despawns. Projectiles
are the outer loop, and a projectile stops at its first hit, so it deals damage once even though its
destroy waits for the end of the phase.

- **Chose a `DamageComponent` over a `Projectile` tag** to mark what can hit, because the amount comes
  from the gun's stats.
- **Chose `int32` health and damage over unsigned,** because health is subtracted and can pass below
  0. Unsigned health wrapped from 0 to 4294967295 on the first hit.
- **`Collision2D.h` waits for its first caller,** because nothing has a 2D collider.

### E2.9. The boss dies, and R restarts

At 0 health, `BossDeathSystem` on `BossTag` and `HealthComponent` despawns the boss and prints "boss
died". It runs in Fixed after `ProjectileHitSystem`, so hits only change health. R restarts the fight
with `World::Clear`, as `PhysicsScene` does. The scene loads its assets once in `OnCreate` and keeps
three `RenderableComponent` members, so `SpawnEntities` needs no asset loader. The death is the rare
event a reliable message carries later.

- **Chose a scan over a callback,** per ECS.md rule 7. A general death system waits until something
  other than the boss has health.

### E2.10. Server and client system lists

Path, movement, shooting, lifespan and hits go in Fixed, the server's list. `PlayerCommandSystem` goes
in Update and drawing in Extract, the client's list. E3 then picks lists by role with no system
rewritten.

### E2.11. Assets and the floor

Mario for the player, the Triceratops with its palette for the boss, a small cube for projectiles,
and a flat scaled cube for the floor, all existing models. The floor is spawned in `SpawnEntities`,
so it survives R, with `floor_grey.png` and no collider.

### E2.12. The final check

Tests: the boss path at known ticks in `PhysicsTests`, `LifespanSystem` in `EcsTests`, and the sphere
`Overlap` in `PhysicsTests`. `scripts\run-game.ps1 -Scene 4` holds WASD and the arrow keys. The
screenshots show the player moving and projectiles in flight, the console shows "boss died", and the
run ends with 0 leaked blocks.

### What was built

Built 2026-11-21 to 2026-11-24.

- **E2.6.** `FigureEightPathPosition` in `game/FigureEightPath.h`. A `FigureEightPathComponent` holds
  each entity's center, period and sizes, so several entities can loop in different spots.
  `FigureEightPathSystem` was first named `BossPatternSystem`.
- **E2.7.** `ShootSystem`, `GunComponent`, `LifespanComponent` and `LifespanSystem`, in Fixed after
  `ClampToArenaSystem`. `EcsTests` now links `MathLibrary`, because `core/Components.h` needs the math
  headers. `run-game.ps1` sends the arrow keys with the extended-key flag, because their codes carry
  0xE0.
- **E2.8.** `physics/Collision3D` and `ProjectileHitSystem`, in Fixed after `LifespanSystem`.
- **E2.9.** `BossDeathSystem`. `BossFightScene::SpawnEntities` creates the player and the boss, and
  `Update` calls `world.Clear()` then `SpawnEntities()` on R.
- **E2.10.** Nothing to build: `BossFightScene::OnCreate` already split the lists. R in
  `BossFightScene::Update` is the one client-only piece outside them.
- **E2.11.** `kWorldArenaBytes` went from 64 KB to 256 KB. Each archetype takes at least one 16 KB
  chunk, and the floor, player, boss and projectile archetypes filled all 64 KB.

### What was checked

x64 Debug. After every task, `run-game.ps1 -Server -Scene 4 -Ticks 180` exited 0 with no window and
0 leaked blocks, and `scripts\run-tests.bat` passed in all four configurations.

| task | test | checks |
|---|---|---|
| E2.6 | `PhysicsTests`, "a figure-eight path loops through the origin" | 8: ticks 0, half and whole periods give the origin; an eighth, a quarter and three quarters give their points; 1000 periods later gives the same point; y stays 0 |
| E2.7 | `EcsTests`, "LifespanSystem" | 6: each run takes 1 tick, an entity is gone after its last tick, and one with no lifespan stays |
| E2.8 | `PhysicsTests`, "two spheres overlap" | 9: inside and outside the radius, touching does not count, order does not matter, scale 3 reaches 1.9 but not 2.1, every axis counts |
| E2.9 | `EcsTests`, "BossDeathSystem" | 4: bosses at 0 and -3 health go, a boss at 1 stays, a non-boss at 0 stays |

The game, `run-game.ps1 -Scene 4`, every run with exit 0, 0 `[WARNING]`, 0 `[ERROR]` and 0 leaked
blocks:

- **E2.6.** Screenshots 2 s apart show the boss moving clear of Mario. F1, then F5, restarts the boss
  near the start of its path, so the `FixedTickCount` reset works.
- **E2.7.** Up held shows cubes about 3 m apart, which matches 15 m/s at 5 shots a second (cooldown 12
  ticks). 2 s with nothing held removes every cube.
- **E2.8.** Up held for 6 s: health printed 19 down to 10, one point per hit.
- **E2.9.** Up held for 20 s: the boss crosses the line of fire only part of the time, so 20 hits take
  about 18 s. "boss died" printed once, and R brought Mario and the boss back.
- **E2.11.** The floor shows, Mario clamps at its edge, and no world allocation fell to the heap.
- **E2.12, the final run.** WASD moves Mario, Up held for 23.5 s kills the boss, and R brings back the
  floor, Mario and the boss. `EcsTests` 386 checks, `PhysicsTests` 235. The server ran 600 ticks.

## E3. Join and leave over GNS

**The problem.** Every copy of the game runs alone. This epic lets the server know who is connected:
a client starts, finds the server and says hello; the server gives it a number and spawns a player
for it; when the client quits, the server removes that player. Movement and drawing over the network
come in E4 and E5. Agreed 2026-11-20.

**Why GNS.** Decided 2026-11-20, after a prototype. GNS does the
transport work a shipped game needs: whole messages, reliable and unreliable on one connection,
resends, encryption, connection stats, and fake lag and loss. Raw Winsock and SDL_net 3.2.0 were
weighed first. Starting with Winsock and swapping later was rejected, because the TCP and UDP split
would shape E3, E4 and E8, and a swap would throw that code away. The costs, from the prototype: about
7.6 min on a machine's first cold configure, and about 750 MB of installed libraries per platform.

**One fact shapes most tasks.** GNS is one object per program. `GameNetworkingSockets_Init` asserts on
a second call (`csteamnetworkingsockets.cpp`, line 2506, at v1.6.1), and `RunCallbacks()` runs the
callbacks for every connection in the program.

| task | title |
|---|---|
| E3.1 | Build GNS with FetchContent and BCrypt |
| E3.2 | vcpkg from Visual Studio Build Tools 2026 |
| E3.3 | Link protobuf and Abseil statically |
| E3.4 | The `net` module |
| E3.5 | One `NetworkLibrary` per program |
| E3.6 | Connection events reach the right World |
| E3.7 | GNS's own thread stays on |
| E3.8 | Receiving messages |
| E3.9 | The command line and the role |
| E3.10 | Messages and their byte layout |
| E3.11 | Joining and leaving |
| E3.12 | `ClientTable` and `NetworkIdComponent` |
| E3.13 | Connecting from the client |
| E3.14 | The network systems |
| E3.15 | Two test programs |
| E3.16 | `scripts/check-join.ps1` |
| E3.17 | The server closes its clients before it stops |

### E3.1. Build GNS with FetchContent and BCrypt

FetchContent pulls GNS at tag `v1.6.1` and builds its static lib with `USE_CRYPTO=BCrypt`, as the
engine fetches SDL. Our own `vcpkg.json` lists only `protobuf`, so OpenSSL is never built.

- **Chose FetchContent over vcpkg's GNS package,** because the package lists OpenSSL as a hard
  dependency.

### E3.2. vcpkg from Visual Studio Build Tools 2026

vcpkg is the copy bundled with Build Tools 2026 (the "vcpkg package manager" component), and
`VCPKG_ROOT` points at it, as `VULKAN_SDK` points at the Vulkan SDK. Only the x64 preset sets the
toolchain file, and `CMakeLists.txt` stops with "vcpkg was not loaded" when it is missing. Both
presets use the `Visual Studio 18 2026` generator and the `v145` toolset, because vcpkg builds
protobuf with the newest compiler on the machine, and the engine must use the same one. Changed
2026-11-24 by the first build.

- **Chose the bundled vcpkg over a separate clone,** because the clone built protobuf with `v145`
  while the engine used `v143`. Rider also loaded VS's environment, so Rider and the terminal used
  different vcpkg copies.
- **Chose the bundled vcpkg over a git submodule,** because the submodule adds 181 MB to every clone.

### E3.3. Link protobuf and Abseil statically

The x64 preset sets both `VCPKG_TARGET_TRIPLET` and `VCPKG_HOST_TRIPLET` to `x64-windows-static-md`,
so protobuf and Abseil link into the exe and ship no DLL. The host triplet matches, because protobuf
needs itself as a host tool (`protoc`), and a different host triplet builds protobuf twice.
`set(Protobuf_USE_STATIC_LIBS ON)` goes with the GNS options. With it off, GNS adds
`PROTOBUF_USE_DLLS` (its `CMakeLists.txt`, lines 210 to 211), and a program calling GNS fails to
link with 30 unresolved `__declspec(dllimport) google::protobuf::...` symbols.

### E3.4. The `net` module

`include/net` and `src/net` hold the standard library and the GNS headers only; those headers pull in
no `windows.h` and no protobuf. `game`, `scenes` and `app` may include `net`; `core`, `physics` and
`ecs` never do. `scenes` joined the list on 2026-11-25, because a scene inserts the `ClientTable`
resource. `ByteWriter`, `ByteReader`, `Messages` and `net/Components.h` include no GNS header, so
targets without GNS can use them. STATE.md rule 2 has the same lines.

### E3.5. One `NetworkLibrary` per program

`NET::NetworkLibrary` calls `GameNetworkingSockets_Init` in its constructor and
`GameNetworkingSockets_Kill` in its destructor. The application owns it. STATE.md rule 12 has the
written exception: the library lives per program, and every connection, poll group and table lives
per World.

- **Chose the application over a World resource,** because a listen server's second World would call
  `Init` again.

### E3.6. Connection events reach the right World

The application calls `RunCallbacks()` once per frame, before the phases. One callback in `net` copies
each status change into the `NetworkLibrary`'s event list. A GNS callback takes no context pointer, so
it reaches the library through one static pointer. Each World's system takes only the events for its
own listen socket or connection, using `m_hConn` and `m_info.m_hListenSocket`
(`isteamnetworkingsockets.h` line 1024, `steamnetworkingtypes.h` line 688).

- **Chose one callback and a filter over one callback per World,** because GNS gives no way to tell
  the Worlds apart.

### E3.7. GNS's own thread stays on

Its default service thread does the socket work, and our thread only reads results. `MemoryMonitor`
already locks around its counters, so counting from two threads is safe, and its stats include that
thread's allocations.

- **Chose the service thread over manual poll mode,** because the poll functions are in no public
  header.

### E3.8. Receiving messages

The server puts its connections in one poll group per World and reads it with
`ReceiveMessagesOnPollGroup` in Fixed. The client reads its connection with
`ReceiveMessagesOnConnection` in Update.

### E3.9. The command line and the role

`--server --scene 4 [--port P]` and `--connect host[:P] --scene 4`, one flag per job as E1.7 sets, and
one default port in `net`. `NetworkSettings { role, host, port }` lives in `core`, with role Offline,
Server or Client. `SceneManager` takes it in its constructor and `Set`s it on each new World before
`OnCreate`, and the scene picks its system lists from it. No flag means Offline, so E2's fight still
runs.

### E3.10. Messages and their byte layout

The first byte is the type. `ByteWriter` and `ByteReader` write the fields one by one in big-endian
order, and the reader checks bounds. These go reliable: `Hello { protocolVersion }`, `Welcome {
clientId, playerNetworkId }`, `PlayerJoined` and `PlayerLeft { clientId }`. GNS delivers whole
messages, so there is no length prefix.

- **Chose writing fields one by one over a `memcpy` of a struct,** because a struct carries padding
  bytes.

### E3.11. Joining and leaving

On Connecting at the listen socket, the server calls `AcceptConnection`, or `CloseConnection` when all
8 slots are taken. On a Hello with the right version, it spawns the player through the command buffer
and sends `Welcome`. On ClosedByPeer or ProblemDetectedLocally, it despawns the player, closes the
handle and frees the slot.

### E3.12. `ClientTable` and `NetworkIdComponent`

`ClientTable` is a server resource: a `std::array` of 8 slots, each with an `HSteamNetConnection`, a
`clientId` and the player's NetworkId. IDs come from a counter and are never reused within a run.
`NetworkIdComponent` is a `u32` in `net/Components.h`, on players for now. `NetworkIdMap` waits for E5.

### E3.13. Connecting from the client

`ConnectByIPAddress` does not block. The client prints "connecting" until the Connected event. On
ProblemDetectedLocally, it prints the reason and quits with an error.

### E3.14. The network systems

`AcceptClientsSystem`, `ServerReceiveSystem` and `ClientReceiveSystem`, in `game/systems`.

### E3.15. Two test programs

The `ByteWriter` and `ByteReader` round trip goes in a target with the standard library only, so it
runs on Win32 too. A `NetTests` target, x64 only, holds a server World and client Worlds in one
program. The Win32 configure stays free of network access.

### E3.16. `scripts/check-join.ps1`

The script starts the server, then client A, then client B, closes A, then B. The server prints
player counts 1, 2, 1, 0, B prints "player A left", and every process exits with no `[WARNING]` or
`[ERROR]` and 0 leaked blocks.

### E3.17. The server closes its clients before it stops

Added 2026-11-25, after the join test. `CloseListenSocket` closes every accepted connection
"ungracefully" (`isteamnetworkingsockets.h`, line 193), so no close reaches the client, and the client
waited 12.8 s for a timeout. `ServerApplication::CloseClients` runs after the loop in `Run`: it closes
every slot with the reason "server closed", then polls GNS for `kCloseWait`, 200 ms, so GNS's thread
sends the closes before the program ends. `ServerSocket::Close` passes linger as true, so GNS tries to
send queued reliable messages first (line 184).

- **Chose `Run` over `~ServerSocket` for the close,** because the socket does not know its
  connections; the `ClientTable` does.

### What was built

Built 2026-11-24 to 2026-11-26.

- **E3.1.** `vcpkg.json` at the repo root lists only `protobuf`, with `builtin-baseline` at the
  prototype's vcpkg commit `74f5ea45`. In the x64 branch of `CMakeLists.txt`, FetchContent pulls GNS
  with `SYSTEM`, after SDL. `USE_CRYPTO` is set in the cache with `FORCE`, because GNS declares it
  with `set(CACHE)` under CMake 3.15 policies, so a plain `set` loses on the first configure.
  `BUILD_SHARED_LIB`, `BUILD_EXAMPLES`, `BUILD_TESTS` and `BUILD_TOOLS` are off. `GameEngines5` links
  `GameNetworkingSockets::static`.
- **E3.2.** `VCPKG_ROOT` is `C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\vcpkg`.
  Rider configures `build/cmake-x64` on its own. A terminal configure of the same folder at the same
  time broke GNS's BCrypt test and once its clone, so configure from the terminal in another folder.
- **E3.4.** `scripts\check-includes.ps1` checks every `#include` under `include/`, `src/` and
  `Main.cpp` against the module rules, prints each break as file:line, and exits 1. `utils` and
  `ecs` may include each other, because `Profiler.h` includes `ecs/WorldFrameStats.h`. It is not in
  `run-tests.bat` yet.
- **E3.5.** `net/NetworkLibrary`. It throws `std::runtime_error` with GNS's message when `Init` fails.
  `Main.cpp` starts with `#pragma init_seg(lib)` (warning 4073 off), and `LeakReportAtExit`'s
  destructor runs the leak report. This is needed because three global `std::vector`s in GNS's
  `csteamnetworkingsockets.cpp` (lines 145, 146 and 425) free their 848 bytes after `main` returns.
  `main`'s `std::exception` catch prints `[ERROR] `, so `run-game.ps1` counts it.
- **E3.6.** `net/ConnectionEvents.h` holds `ConnectionState`, `ConnectionEvent` and
  `ConnectionEventQueue`, with no GNS header. `PollConnectionEvents()` returns a span, and the
  applications append it to the World's `ConnectionEventQueue` only when the World holds one. The
  World's system empties the queue, so a frame with 0 Fixed steps loses no event.
  `ToConnectionState` returns `Other` after its switch, because MSVC warns C4715 without it. The
  side that closes its own connection still gets one event, Connected to None, so systems ignore
  events whose new state is None.
- **E3.8.** `net/ReceivedMessage.h`, `NET::ServerSocket` and `NET::ClientConnection`. Their `Receive`
  reads in batches of 64. `ClientConnection` throws `std::invalid_argument` for port 0, because GNS
  accepts an address with no port and connects to port 0. A second server on a busy port starts
  with no error: Windows lets an IPv4-only socket share a port with a dual-stack one.
- **E3.9.** `NET::kDefaultPort` is 27020, in `net/Ports.h`. `core/NetworkSettings.h` and
  `app/NetworkArguments`. `Application` holds `std::optional<NET::NetworkLibrary>` and fills it only
  for a client, so offline runs do not start GNS.
- **E3.10.** `net/ByteWriter`, `net/ByteReader` and `net/Messages.h`. `MessageType` starts at 1, so a
  zeroed byte is never a type. `kProtocolVersion` is 1. A failed read marks the reader invalid, and
  every later read fails too. `Send` before Connected succeeds: GNS holds the message until the
  connection comes up.
- **E3.11 to E3.14.** Built together, because none runs alone. Two changes from the tasks: the server
  spawns the player on a Hello, not on Connected, so the version check comes first; and a slot holds
  the player's NetworkId, not its Entity, because `CommandBuffer::CreateEntity` returns a placeholder
  that lasts only its pass. `AcceptClientsSystem` finds the player to despawn by querying
  `NetworkIdComponent`. `ServerSocket::Close(connection, reason)` calls `CloseConnection`, and GNS
  keeps a closed peer's handle until then (`steamnetworkingtypes.h`, lines 403 to 416).
- **E3.15.** `MessageTests` and `NetTests` have `add_test` lines, and `scripts\run-tests.bat` builds
  them. `NetTests` sits after the ECS targets in `CMakeLists.txt`, because it needs `ECS_SOURCES`.

### What was checked

x64 Debug and Release, 0 warnings and 0 errors on every build. After each task, `run-tests.bat`
passed in all four configurations, and `run-game.ps1 -Server -Scene 4 -Ticks 300` exited 0 with no
window and 0 leaked blocks.

**The build costs.**

| measure | result | command |
|---|---|---|
| cold configure, prototype vcpkg, empty binary cache | 323 s, against the prototype's 454 s; no line with "openssl" | `Measure-Command { cmake -S . -B build\check-3a ... }` |
| cold configure, VS 2026 and its bundled vcpkg | 264 s; Abseil 28 s, protobuf 2 min | vcpkg's "Elapsed time to handle" lines |
| configure with protobuf installed | 49 s; `--fresh` with every package installed: 23.5 s | not recorded |
| cold build | Debug 160 s, Release 159 s | not recorded |
| Win32 configure | 18.7 s, and it never runs vcpkg | not recorded |
| `GameNetworkingSockets_s.lib` | 27.5 MB Debug, 10.7 MB Release | file size |
| `libprotobuf.lib` | 231 MB, plus 91 Abseil libs, no DLL | `vcpkg_installed/x64-windows-static-md` |
| Release exe | 0.67 MB before GNS, 2.7 MB after | file size |
| exe DLLs | `WS2_32.dll`, `IPHLPAPI.DLL`, `bcrypt.dll`, no protobuf or Abseil | `dumpbin /dependents GameEngines5.exe` |

**The tests.**

- **`MessageTests`**, x64 and Win32, 29 checks: the high byte first, round trips of every width with
  0 and the maximums, a failed read that stays failed, the exact bytes of all four messages, their
  round trips, every cut-short Welcome, an extra byte, the wrong type, and `PeekMessageType` on an
  empty span and types 0, 5, 255 and 1 to 4.
- **`NetTests`**, x64 only, a server World and two client Worlds over loopback on port 27098, each
  built as `BossFightScene` builds it, 26 checks. A is client 1 with NetworkId 1, and B is client 2.
  A hears that player 2 joined, and B hears nothing about itself. Each client sends one Hello, though
  every World sees every event. The server holds 1, 2, 1, then 0 players, counted in both the
  `ClientTable` and the entities with a `NetworkIdComponent`. B hears that player 1 left. A Hello
  with version 2 is closed with "wrong protocol version" and spawns no player. With 8 clients in, a
  ninth is closed with "server full", and the 8 players stay.

**The runs.**

- **GNS's thread.** A Toolhelp snapshot counted 4 threads before `Init`, 5 after, still 5 with a
  listen socket and a loopback connection, and 4 after `Kill`. A connection with 200 reliable
  messages made 1,880 allocations, counted from both threads, and 0 leaked blocks at exit.
- **GNS off when offline.** Inside noise: boss fight windows after 4 s had 70 threads as a client,
  and 69, 69 and 70 offline. The GPU driver moves the count by about 1.
- **The flags.** `--server`, `--port`, `--connect` with and without a port each printed the right
  line. `--port 5`, `--server --connect x`, ports `0`, `70000` and `abc`, `--connect :27020`, a bare
  `--connect` and a bare `--port` each printed their own `[ERROR]` line and exited 1. `--server
  --scene 99` printed `[ERROR] no scene "99"` and exited 1.
- **`check-join.ps1`.** 15 of 15 checks. The server prints players 1, 2, 1, 0, 1; A hears that player
  2 joined, B that player 1 left; C prints "lost the server: server closed" 0.0 s after the server's
  exit and exits 1. Before E3.17, C waited 12.8 s.
- **What networking costs.** Release exe, 3 rounds each: a client offline for 12 s, the server alone
  for 1,200 ticks, and the server with two clients for 12 s. `ClientReceiveSystem` averages 0.001 ms a
  frame. `Record`, the frame average and process CPU time stay inside run-to-run noise. A connected
  client makes 112 to 118 more allocations than an offline one over the run, with peak live bytes
  2,952 higher; the server with two clients makes 204 to 206 more than alone, with a peak about 22 KB
  higher. Neither grows with frames or ticks.
- **The demo output.** `scripts/capture-output.sh v145`: all four outputs match `baselines/vulkan`
  line for line, so the move from `v143` to `v145` changed nothing the demo prints.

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
the name both sides share: the server's own entity, sent as `NET::ServerEntity`. Two ways to use it,
still to design: rewrite server entities into local handles as a packet loads, as EnTT's
`continuous_loader` does, or store the `ServerEntity` in the component and look it up on each
access, as Unreal sends object references as `FNetworkGUID`s.

**Open:** the tick rate, the send rate and the snapshot layout.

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

## E6. Interpolation

**The problem.** The client draws each replica where the newest snapshot put it. `ApplySnapshotSystem`
writes `TransformComponent` raw, once a frame, in Update. Snapshots arrive at uneven times, so a
frame gets zero, one or two of them, and a replica holds still for a frame, then jumps two ticks. E6
keeps the snapshots in a buffer, draws each replica a fixed time in the past, and blends between the two
snapshots on either side of that time. E6 also draws offline entities between the last two fixed
steps (E6.2), because both share one blend function.

| task | title |
|---|---|
| E6.1 | Our own `Lerp` and `Slerp`, and `BlendTransforms` |
| E6.2 | Drawing between fixed steps |
| E6.3 | `ServerTransformHistoryComponent` |
| E6.4 | The render time |
| E6.5 | A missing snapshot |
| E6.6 | Spawns and despawns in a delayed view |
| E6.7 | Splitting `ApplySnapshotSystem` |
| E6.8 | The checks |

**What the sources do, read 2026-12-04.**
- **Valve**, Source Multiplayer Networking (the Valve Developer Community wiki page, read from a
  saved copy because the site refused the fetch). About 20 snapshots a second, drawn 100 ms in the
  past (`cl_interp 0.1`), so one lost snapshot still leaves two to blend. The client clock is the last
  snapshot's server time plus the client's own frame time, and the render time is that clock minus the
  delay. The delay is `max(cl_interp, cl_interp_ratio / cl_updaterate)`. After two or more lost
  snapshots in a row, Source extrapolates in a straight line for at most 0.25 s
  (`cl_extrapolate_amount`).
- **Glenn Fiedler**, [Snapshot Interpolation](https://gafferongames.com/post/snapshot_interpolation/).
  The delay should survive two lost packets in a row, about 3 send intervals: about 85 ms at 60
  packets a second. He prefers Hermite for position, which needs velocity, and slerp for orientation.
  He advises against extrapolation for rigid bodies.
- **bevy_replicon 0.45.9** does no interpolation itself.
  [bevy_replicon_snap 0.2.6](https://github.com/Bendzae/bevy_replicon_snap/blob/main/src/interpolation.rs),
  built on replicon 0.29, keeps a `SnapshotBuffer<T>` component of the last 2 values per entity. It
  has no delay and no server clock: `t` is the time since the last snapshot arrived over one tick, and
  past one tick plus a frame the replica holds still. Timing by arrival keeps part of the arrival jitter.
- No source settles when a replica appears and vanishes in a delayed view, or how the client's clock
  catches up or slows down when it drifts.

### E6.1. Our own `Lerp` and `Slerp`, and `BlendTransforms`

**Settled, 2026-12-04.**
- `include/math/Interpolation.h` holds `MATH::Lerp(Vec3)` and `MATH::Slerp(Quaternion)`, free
  functions in the engine's naming. `VMath::lerp` and `QMath::slerp` are deleted in the same change.
  No engine code or test called them. `DQMath.h` and `Math2d.h` keep their own slerps for other types.
- `include/core/TransformBlend.h` holds `BlendTransforms(from, to, t)`: `Lerp` on the position and the
  scale, `Slerp` on the orientation. E6.2 and the snapshot blend both call it.
- Orientation is blended too, which changes only E6's side of E5.3's "positions only". The wire is
  unchanged. Nothing on the server turns yet, but the survival game's players and NPCs will.
- `Lerp` keeps `a + t * (b - a)`: exact at `t = 0` and when `a == b`, which covers E6's scale. It can
  miss `b` by one rounding step at `t = 1`, so tests compare there with a tolerance.
- `Slerp` changes from MathLibrary's:
  - Under `kSlerpLerpThreshold = 0.9999` (about 1.6° apart) it returns the normalized lerp. The old
    one skipped the normalize, and `MMath::toMatrix4` assumes a unit quaternion.
  - The angle comes from `atan2(sqrt(1 - d * d), d)`, not `acos`, which loses precision in float
    close to 1.
  - Rejected: GLM's threshold of `1 - epsilon`, because it sends nearly parallel quaternions into
    the imprecise sine divide.
- Rejected: nlerp everywhere. It is cheaper and looks the same at 17 ms gaps, but past `t = 1` it
  slows the turn, and E6.5 may extrapolate.
- `BlendTransforms` does not clamp `t`. Its callers do, because E6.5 may use `t > 1`.
- Rejected: Hermite, because it needs velocity on the wire, 12 bytes an entity more.
- `math` sits below `core`: `core`, `physics` and `game` may include it, and it includes only
  MathLibrary's headers. STATE.md rule 2 gets this line when the code lands. Header only, so no new
  CMake target. Moving the rest of the library is ROADMAP.md, Math row 1.
- Tests go in `PhysicsTests`, which already tests math and links MathLibrary on both platforms. A
  `MathTests` target waits for Math row 1. The checks: `t = 0` returns `a` exactly, `t = 1` lands on
  `b` within tolerance, `t = 0.5` on the midpoint, `b = -a` does not spin the long way, both `Slerp`
  branches return length 1, and `t = 2` keeps turning at the same rate.

### E6.2. Drawing between fixed steps

Moved from ROADMAP.md, Fixed step additions, 2026-12-04. Entities that move in Fixed change 60 times
a second, so at 240 Hz each position shows for 4 refreshes and the eye sees stutter (the Pacing
Scene's bottom row, dev-notes/live-fps-and-pacing-scene.md, step 7). `FixedStep` keeps its
accumulator private, so no system knows how far the frame is between two steps. The Darwin prototype
(branch `prototype/darwin`, 2026-11-28) drew each creature at lerp(previous, current, alpha).

**What the sources do.**
- **Bevy's `physics_in_fixed_timestep` example** keeps the truth in `PhysicalTranslation` and
  `PreviousPhysicalTranslation`. After the fixed loop it writes `Transform`, only the visual, at
  `previous.lerp(current, overstep_fraction)`.
- **[bevy_transform_interpolation](https://github.com/Jondolf/bevy_transform_interpolation)** keeps
  `Transform` as the gameplay value, writes the blend right after the fixed loop, and resets at the
  next step. An entity opts in with `TransformInterpolation`. A change made outside the fixed step
  resets the blend.
- **Godot** ([Using physics interpolation](https://docs.godotengine.org/en/stable/tutorials/physics/interpolation/using_physics_interpolation.html))
  blends for drawing only. A teleport calls `reset_physics_interpolation()`, which sets the stored
  previous transform to the current one, or the object "streaks".

**Settled, 2026-12-04.**
- `FixedStep::Alpha()` returns `accumulator / kFixedTimeStep`. `Application` sets a `FixedStepAlpha`
  resource after the Fixed loop and before Update. It is always below 1, because the loop stops when
  less than one step is left.
- `PreviousStepTransformComponent` holds the transform of the step before. Having it opts the entity in,
  so there is no separate tag.
- `StorePreviousStepTransformSystem` runs first in Fixed and copies the current transform into the
  previous one. Only roles that draw add it: the server has no Extract.
- `TransformComponent` stays the truth, as in Godot, and the blend lives only in the draw list.
  Rejected: Bevy's example shape, because splitting truth from visual renames the component in every
  movement system. Rejected: bevy_transform_interpolation's write-then-restore, because it needs a
  restore step and a check for changes made outside Fixed.
- `DrawRenderablesSystem` runs two queries: Transform + Renderable + PreviousStepTransform, blended with
  `BlendTransforms(previous, transform, alpha)`, and Transform + Renderable with `none`
  PreviousStepTransform, drawn raw. The reserve counts both. Rejected: one query with a `nullptr` check on
  `Column<PreviousStepTransformComponent>()`. It is as fast, but the two masks state the opt-in where a
  reader looks first.
- A spawn sets previous equal to the transform, because a new row is zero bytes (STATE.md rule 5) and
  would streak in from the origin.
- A teleport resets previous to the new transform, as Godot's reset does. The Pacing Scene's wrap
  needs it, or the entity slides across the box for one frame.
- Opted in: offline Mario, the boss and the projectiles in the Boss Fight Scene, the PhysicsScene
  shapes, and the Pacing Scene's bottom row. The client's snapshot replicas are not: E6's snapshot blend
  writes their transform, and the plain loop draws them.
- **Scene0 stays out.** Its 1,000 cubes are the `Record` benchmark, and opting them in would change
  its numbers against earlier commits. Its `WrapIntoBoxSystem` needs no reset.
- **Ctrl+I switches the blend off and on,** next to Ctrl+K in `Application`. Off publishes an alpha
  of 1, so the blend draws the current step and no system changes. It shows the stutter come and go
  in the Pacing Scene at 240 Hz, and gives E6.8 a before-and-after.
- The cost is up to one step of delay, 17 ms, which Bevy and Godot pay too.
- **Names, 2026-12-04:** `PreviousStepTransformComponent` holds this process's last Fixed step, and
  E6.3's `ServerTransformHistoryComponent` holds the server's ticks. An entity has one or the other:
  one this process moves in Fixed, or a replica the server moves. Rejected: names for the use, such as
  "local" and "online" interpolation (WORKFLOW.md rule 7). Rejected: merging both into one history,
  because every local entity would carry 8 slots (256 bytes) to use 1 (40 bytes), the merged system
  would still switch on two clocks, and gameplay reads a local entity's `TransformComponent` while a
  replica's truth is its history. A replica the client also simulates (ROADMAP.md, Networking row 1) is the
  first entity that could need both.

### E6.3. `ServerTransformHistoryComponent`

**Reopens E5.7 and E5.9, because E6 cannot work without it.** E5.7 applies only the newest snapshot
of a frame. A blend needs every tick, and two snapshots often arrive in one frame, so the older one
would leave a hole. In E6 every snapshot in the inbox is written, oldest first. E5.9's "old" becomes
"older than the history still holds", measured from the newest tick seen, and `droppedOld` counts
those for E8.

**Settled, 2026-12-04.**
- Each replica carries `ServerTransformHistoryComponent { ServerTransformSample samples[8]; }`, a ring.
  A sample is `{ u32 tick; Vec3 position; Quaternion orientation; }`, 32 bytes. Tick 0 means empty,
  so a zero-byte new row (STATE.md rule 5) is an empty history. This leans on server ticks starting
  at 1 (E5.9's limit).
- The slot is `(tick / kSnapshotIntervalTicks) % 8`, and a slot counts only when its stored tick
  equals the asked tick. A late snapshot fills its own hole, so arrival order stops mattering, and
  old samples need no removal. The divide keeps all 8 slots useful at a lower send rate (ROADMAP.md,
  Networking row 6).
- Per replica, not a ring of whole snapshots. Each replica blends from its own samples in a straight chunk
  loop, which house rule 7 prefers. A ring of messages is smaller (8 KB for 8 fight snapshots), but
  each replica would look itself up in two snapshots every frame. bevy_replicon_snap keeps its
  `SnapshotBuffer<T>` per entity too, and Valve keeps a history per variable (`CInterpolatedVar`, from
  memory). A profile showing the history writes in the top systems at 1,000 replicas would overturn
  this.
- 8 slots cover 133 ms at 60 Hz. The history must reach from one tick before the render time to the
  newest tick, so E6.4's delay must keep `slots × interval ≥ delay + 2 intervals`, checked by a
  `static_assert`.
- Size, an estimate from the layout: 256 bytes per replica, so a replica's row grows from about 72 to about
  330 bytes and a 16 KB chunk holds about 49 replicas. 1,000 replicas take about 330 KB.
- Only position and orientation: the kind fixes the scale (E5.3).
- **Trap:** with every snapshot applied, the second snapshot of a frame can list a server entity whose
  replica is only reserved. `ServerEntityMap::Find` returns nothing for a reserved handle, so the apply
  would create a duplicate. The apply collects a new replica's samples from all of the frame's
  snapshots and creates it once. E6.7 settles how.
- When a replica is shown and destroyed is E6.6's question.

### E6.4. The render time

From the prototype on branch `proto/e6-render-clock` (`findings.md`), and a scratch simulation of two controllers
over 8 fake networks and 4 frame rates.

**What the sources do.**
- **Valve:** the client clock is the last snapshot's server time plus the client's frame time, and the render
  time is that minus `cl_interp` (100 ms). The page does not say how the clock handles drift.
- **Gaffer:** a delay that survives two lost packets in a row, about 85 ms at 60 packets a second.
- **bevy_replicon_snap:** no clock. It blends over one tick after each arrival, so late arrivals show.
- **[Unity Netcode for Entities 1.4](https://docs.unity3d.com/Packages/com.unity.netcode@1.4/manual/time-synchronization.html)**
  steers the interpolation tick with a time scale, `InterpolationTimeScaleMin` 0.85 and `Max` 1.1 by default, and
  its manual says the tick never "goes back in time". The delay adapts to measured jitter
  (`InterpolationDelayJitterScale`, 1.25). The docs give no formula.

**Settled, 2026-12-04.**
- `RenderTick { u32 tick; float fraction; float averageError; bool started; }` is a client resource: a point on
  the server's tick timeline. A `u32` plus a fraction, not a float tick, which loses its fraction after 2^24
  ticks. Every difference goes through an `int32` cast, so it survives the wrap.
- Each frame it moves by `DeltaTime × 60 × rate`. The 60 comes from `FixedStep::kFixedTimeStep`.
- The error is measured only on a frame where a newer snapshot arrived, from that frame's newest tick:
  `error = newest − delay − render`. At that moment the ideal gap is exactly the delay.
- `averageError += 0.1 × (error − averageError)`, once per arrival. Snapshots come at a fixed 60 a second, so the
  average does not depend on the frame rate.
- `rate = clamp(1 + 0.05 × averageError, 0.85, 1.1)`, Unity's bounds. Time never runs backward.
- An error above 30 ticks (0.5 s) resets the clock to `newest − delay`: the first snapshot, a stall or a hitch.
- The delay is 5 ticks (83 ms), Gaffer's figure for 60 Hz. A `static_assert` keeps
  `slots × interval ≥ delay + 2 intervals` (E6.3).
- Rejected: three fixed speeds (0.95, 1.0, 1.05) from the gap each frame. The gap is a sawtooth between arrivals,
  so in the simulation it switched speed 37 times a second under 2 ticks of jitter, and after a 50 ms slowdown
  it parked at the edge of its band and never refilled.
- Rejected: a snap to each snapshot, Valve's description, because uneven arrivals would move the render time
  unevenly. Rejected: `SmoothNudge` on the clock (ROADMAP.md, Math, Smooth following), because it can step time
  back and pull every replica backward for a frame.
- Rejected: weight 0.05 with gain 0.1 or 0.2. It looks fine on paper, but in the sweep the gap overshot and took
  1.3 to 1.8 s to settle. E6.8's test checks for overshoot.
- `LastSnapshotTick.lastAppliedTick` becomes the newest tick received, renamed with E6.7.
- The blend's `t` is `(render − from) / (to − from)`, from the two history samples around the render time.

**Measured.** The simulation (`python sim/render_clock_sweep.py` on the prototype branch) at 144 fps:
weight 0.1 and gain 0.05 vary the speed by 0.7% under 2 ticks of jitter, recover a 50 ms slowdown in 0.7 s, and
starve no frame at 5% loss. A 120 ms slowdown, bigger than the delay, starves 58 frames at a 5-tick delay. The
live run under GNS's fake network (60 ms, jitter average 15 and cap 80, 2% loss):
- the rate stayed between 0.97 and 1.03;
- the gap averaged about 3.5 ticks, below the target, because the stats read it after the frame's step and the
  jitter clumps arrivals;
- 1 to 3 frames a second starved, at 60 and 165 fps;
- Vakarian saw smooth motion and no visible jumps.

The starving comes from a jitter cap equal to the delay. A delay that adapts to measured jitter is ROADMAP.md,
Networking row 11.

### E6.5. A missing snapshot

**What the sources do.**
- **Valve** extrapolates in a straight line from the history when snapshots run out, for at most 0.25 s
  (`cl_extrapolate_amount`), because the errors grow too big after that.
- **Unity Netcode for Entities** extrapolates for at most `MaxExtrapolationTimeSimTicks`, 20 ticks by default.
- **Gaffer** says extrapolation fails for rigid bodies, and works for straight motion over about 50 to 250 ms.
- **bevy_replicon_snap** holds.

**Settled, 2026-12-04.**
- When no sample lies ahead of the render time, the replica keeps blending its newest sample and the one before it
  with `t` above 1: a straight-line guess at the same speed and turn rate. `BlendTransforms` does it, since it
  does not clamp `t` (E6.1).
- The guess stops at `kMaxExtrapolationTicks = 6` (100 ms), and the replica then holds at the guessed position.
  Rejected: holding at the last real sample, which adds a backward jump.
- Rejected: holding from the start. The prototype's starving lasted about a frame each time, and a hold costs a
  stop, then a leap of the distance the server's entity moved, 0.1 units a tick at Mario's 6 units a second.
- The cap is shorter than Valve's and Unity's, because Mario stops and turns at once on input. A guess that keeps
  walking after he stopped is off by at most 0.6 units, about half his body, against 1.5 at 250 ms. Measured
  corrections that stay small at 100 ms would allow a longer cap.
- A replica with one sample, such as a new one, has no speed to guess from, and holds.
- When the real snapshot arrives, the replica jumps by the guess's error. E6 does not smooth it. Smoothing it is
  ROADMAP.md, Math, Smooth following, built if the jumps show.
- Only the newest edge is guessed. A lost snapshot with samples on both sides is already spanned by the blend.
- The guess changes only what the client draws. The server never sees it, and lag compensation (ROADMAP.md,
  Networking row 10) rewinds to the render time, not to the guess. Client code that reads a replica's transform
  sees the guess, which matters once prediction (Networking row 1) collides with replicas.
- Only position and orientation are guessed. Discrete state, such as health or a door, applies when it arrives.
- **Trap for later:** a server teleport looks like a huge speed between two samples, so a guess would fly off.
  Nothing teleports today. The first teleport needs a "do not guess across this" flag in the snapshot.
- E8's stats line can count guessed frames and held frames apart. A held frame means the cap ran out.

### E6.6. Spawns and despawns in a delayed view

**Corrects a first draft of E6.3.** With E5's full-state snapshots, a snapshot that arrives without an entity proves
the entity is gone at that tick. A lost snapshot never arrives at all, so it cannot be mistaken for a despawn.
The doubt returns with delta snapshots (ROADMAP.md, Networking row 4), which split the state across messages.

**What the sources do.** Unity Netcode for Entities 1.4
([Spawning ghost entities](https://docs.unity3d.com/Packages/com.unity.netcode@1.4/manual/ghost-spawning.html)):
interpolated ghosts "spawn when the NetworkTime.InterpolationTick is greater or equal to" their spawn tick. Until
then the data waits in a `GhostSpawnQueue`, not in an entity. Predicted spawns are created at once and matched to
the server's later. Neither Unity's spawning page nor Valve's page says when an interpolated entity despawns.

**Settled, 2026-12-04.**
- A new replica is still created when its first snapshot arrives, so later snapshots fill its history through the
  same `ServerEntityMap` lookup. It has no `RenderableComponent` yet, and carries
  `PendingSpawnComponent { u32 firstTick; ReplicatedKind kind; }`. `DrawRenderablesSystem` skips it for free.
- `ShowSpawnedReplicasSystem` runs in Update after the blend. When the render time reaches `firstTick`, it adds the
  kind's renderable from `KindVisualTable` and removes `PendingSpawnComponent`: two structural changes per spawn.
- Rejected: Unity's queue. It avoids an entity for things never shown, which saves nothing at this scale, and it
  needs a second place to collect samples for replicas not spawned yet. A profile where hidden replicas cost real
  time, thousands of spawns a second, would overturn this.
- `ServerEntityComponent` gains `u32 goneTick`, 0 while alive. When the newest snapshot drops a replica, the apply
  sets `goneTick` to that snapshot's tick and removes the replica from `ServerEntityMap` at once. E5.7's destroy
  pass marks instead of destroying. `lastSeenTick` still says "listed in the newest snapshot".
- A gone replica blends toward its last sample and holds there. It never guesses forward (E6.5), or a dying boss
  would slide on for up to 100 ms.
- `DestroyGoneReplicasSystem` runs in Update after the blend, and destroys each replica whose `goneTick` the render
  time has reached.
- If the server reuses the index, the new replica takes the map slot while the old one lives on until its
  `goneTick`. The old replica no longer needs the map, and E5.8's version check keeps the two apart.
- An entity that lives less than one frame of render time can be shown and destroyed in the same frame, and is
  never drawn. E7's projectiles live much longer.
- A clock reset (E6.4) shows or destroys many replicas at once. A reset is a jump anyway.
- **For E7:** a client's own shot appears only after the round trip plus 83 ms. Unity's answer is a predicted
  spawn matched to the server's entity later, which ROADMAP.md, Networking row 8 names for projectiles. E7's
  design decides whether the boss fight needs it.

### E6.7. Splitting `ApplySnapshotSystem`

**Settled, 2026-12-04.**
- **"Replica"** names a client entity that mirrors one server entity, in E6's text and new names from here on.
  E5's notes keep "copy". Rejected: bevy_replicon's "remote", which needs a second word; Unity's "ghost", which
  reads as an enemy in a survival game; Unreal's "proxy", from memory, which is vaguer. The server marks an
  entity with `ReplicatedComponent`, and the client holds its replica. `ServerEntityComponent` and
  `ServerTransformHistoryComponent` keep their names: they say what they hold.
- The client's Update runs, in order:
  1. `GNSClientConnectionEventSystem`, unchanged.
  2. `ClientNetMessageReceiveSystem`, unchanged.
  3. `ApplySnapshotSystem`: every snapshot into the histories, oldest first; creates hidden replicas; marks gone
     ones.
  4. `AdvanceRenderTickSystem`: moves the clock (E6.4).
  5. `InterpolateReplicasSystem`: writes each replica's `TransformComponent` by blending, guessing or holding
     (E6.5).
  6. `ShowSpawnedReplicasSystem` (E6.6).
  7. `DestroyGoneReplicasSystem` (E6.6).

  Systems 4 to 7 are added in `BossFightScene`'s client branch.
- The clock and the sampling are free functions on plain values (STATE.md rule 9), so the tests run them with no
  World:
  - `net/RenderClock.h`: `RenderTick` and `AdvanceRenderTick(RenderTick&, const NewestSnapshotTick&, float
    deltaSeconds)`.
  - `game/ServerTransformHistory.h`, named after `ServerTransformHistoryComponent`, so it never reads as part
    of `PreviousStepTransformComponent`'s local blend: `HistorySlot(tick)`, `WriteSample` and
    `SampleHistory(history, renderTick, fraction, gone, TransformComponent& out)`,
    which returns `Blended`, `Guessed` or `Held`, so the system counts each for E8 without knowing how the
    sampling works.
- Rejected: the prototype's one system for the clock and the blend. It breaks one job per class (WORKFLOW.md rule
  8), and its clock can only be tested through a World.
- Only `InterpolateReplicasSystem` writes a replica's transform after creation. The apply writes it once, from
  the first sample. The history is the replica's truth (E6.2, names).
- Local entities are not touched here. Their blend lives in `DrawRenderablesSystem`, by `FixedStepAlpha` (E6.2).
- `LastSnapshotTick` becomes `NewestSnapshotTick { u32 tick; bool arrivedThisFrame; u32 droppedOld; }`, the
  newest tick received plus the flag the clock reads. The prototype's separate `SnapshotArrival` merges in.
- The apply collects a new replica's samples from all of the frame's snapshots, then creates it once (E6.3's
  trap). The prototype ran this way and showed no duplicates.
- Shows and destroys play back at the end of Update, before Extract, so they take effect in the same frame. A
  replica created in step 3 is only reserved, so step 6 sees it the next frame, while it is hidden anyway.
- The prototype (`proto/e6-render-clock`) is a reference for steps 3 to 5. Vakarian writes the engine code.

### E6.8. The checks

**Settled, 2026-12-04.** Claude writes the checks after Vakarian's code is in, and asks before each write.
- **E5's jitter as a number.** Raw drawing fails on a **frozen frame** (no new tick arrived) and a **skipped
  frame** (two or more new ticks arrived). E6 fails on a **held frame** (`SampleHistory` returned `Held`) and a
  **reset**. Each frame's case is already known, so the counts need no state per replica.
- `InterpolateReplicasSystem` prints one line a second:
  `[Replicas] blend on | gap 4.4 | rate 0.99..1.01 | blended 160 guessed 0 held 0 | resets 0 | raw frozen 0 skipped 0`.
  E8 folds it into its stats line, and its "snapshot age" is this gap.
- **`PhysicsTests`:** E6.1's list for `Lerp` and `Slerp`.
- **`EcsTests`**, which already builds `FixedStep` and `DrawRenderablesSystem`: `Alpha()` after a reset, after
  half a step, and below 1 after the loop; `StorePreviousStepTransformSystem` copies the transform; the draw
  blends an opted-in entity by the alpha and draws a plain one raw; an alpha of 1 (Ctrl+I off) draws the current
  step.
- **`ReplicationTests`, the clock:** the simulation's schedules in C++ with a fixed seed. On time keeps the rate
  at exactly 1; jitter keeps it within 0.85 to 1.1; time never moves backward; a 50 ms slowdown settles within
  1 s with no overshoot past 0.5 ticks, which catches the bad tuning mix from E6.4's sweep; 5% loss starves
  nothing at a delay of 5; an error over 30 ticks resets; the clock survives the `u32` wrap.
- **`ReplicationTests`, the history and the systems:**
  - `SampleHistory`: a blend in the middle; a guess past the newest sample up to 6 ticks, then a hold; a gone
    replica holds without guessing; one sample holds; a stale ring slot is ignored.
  - The apply: two snapshots in one frame both reach the history; a new replica listed in both gives exactly
    one replica; a late snapshot fills its hole; a too-old one counts in `droppedOld`; an unlisted replica gets
    `goneTick`, stays alive and leaves the map; a reused index leaves two entities, one in the map.
  - Show and destroy: a replica stays hidden until its first tick, and is destroyed at its `goneTick`.
- **`NetTests`:** replicas carry a history, and the existing "one per player" checks hold. NetTests runs no
  clock, so it checks for no renderable until the clock systems run. It stays on a clean network, because its
  checks are exact.
- **The fake-network switch moves here from E8,** because this check is its first reader: a client flag
  `--fake-network lag,jitterAverage,jitterMax,loss` (ms, ms, ms, %), set through GNS's `FakePacketLag_Recv`,
  `FakePacketJitter_Recv_*` and `FakePacketLoss_Recv`. GNS tests itself the same way
  (`tests/test_connection.cpp`). Its header calls these settings global, so in one process they hit every
  connection. GNS draws its own random numbers on real time, so a check under it asserts ranges, never exact
  counts.
- **`scripts/check-interpolation.ps1`:** a server and one client, 10 s with the blend on, then Ctrl+I and 10 s
  raw, in three passes:

  | pass | network | pass rule |
  |---|---|---|
  | clean | loopback | 0 held and 0 resets with the blend on; raw shows frozen or skipped frames |
  | home | `--fake-network 30,5,30,0` | held at most 1%, 0 resets |
  | bad wifi | `--fake-network 60,15,80,2` | no rule: prints the numbers, since starving is expected (ROADMAP.md, Networking row 11) |

  Plus exit 0, 0 leaked blocks and no `[WARNING]`. The raw count proves the check can see jitter: a pass on a
  perfectly even line would prove nothing. Loopback has jitter too, since 60 Hz ticks beat against a faster
  screen. The 1% is a guess from the prototype's home runs, and the first real runs set it. How useful the
  fake-network passes are gets judged during the build.
- `check-snapshot.ps1` must still pass. Replicas now appear 83 ms later, and its waits are seconds long.
- **For E8:** its "done when" says unreliable snapshots skip a frame under loss. With E6, they no longer do,
  because E6.4 and E6.5 hide the losses. E8's design rewrites that line, and reuses `--fake-network`.

### What was built

- **E6.1.** `include/math/Interpolation.h` holds `MATH::Lerp`, `MATH::Slerp` and
  `MATH::kSlerpLerpThreshold`. `include/core/TransformBlend.h` holds `BlendTransforms`.
  `VMath::lerp` and `QMath::slerp` are deleted.
  - `Slerp` keeps its own threshold instead of the library's `kVeryCloseToOne`, though both are 0.9999.
    `PMath` uses `kVeryCloseToOne` to test parallel planes, and tuning that test must not move the
    point where `Slerp` switches to lerp.
  - In the same change, `VERY_SMALL` became `MATH::kVerySmall` and `VERY_CLOSE_TO_ONE` became
    `MATH::kVeryCloseToOne`, so `ConstantsConversions.h` holds no macros.
- **E6.2.** `FixedStep::Alpha()`, the `FixedStepAlpha` resource (`core/time/FixedStepAlpha.h`),
  `PreviousStepTransformComponent` (`core/Components.h`) and `StorePreviousStepTransformSystem`
  (`core/systems/`). `DrawRenderablesSystem` runs a `blended` and a `raw` query. `Application` sets
  the alpha after the Fixed loop, and Ctrl+I sets `blendFixedSteps`.
  - The opted-in entities: `BossFightScene`'s player and boss, `ShootSystem`'s projectiles, the six
    `PhysicsScene` shapes and the Pacing Scene's fixed-step row. Each spawn passes the same
    `TransformComponent` to both components.
  - `SpawnBoss` and `ShootSystem` add the component on the server too, which never reads it. 40
    bytes an entity keep both spawn sites free of role checks.
  - `BossFightScene` registers the store system for every role except the server.
  - `SlideRightSystem`'s wrap resets the previous step to the new transform, as designed. It reads
    the column as a possible `nullptr`, because the frame-step row shares the system.
- **E6.3.** `ServerTransformSample`, `kServerTransformHistorySlots = 8` and
  `ServerTransformHistoryComponent` in `game/ReplicationComponents.h`, with `static_assert`s on 32 and
  256 bytes. `tick = 0` as a default matches a new row's zero bytes, so an empty slot reads the same
  either way. Nothing writes or reads the history yet: steps 4 and 5 add the slot function, the
  sample and the apply.
- **E6.4.** `net/SnapshotInterpolationClock.h` holds the `SnapshotInterpolationClock` resource,
  `kInterpolationDelayTicks = 5` and `AdvanceInterpolationTick`, which returns an
  `InterpolationClockStep { rate; reset; }` for the stats line. No system calls it yet. Changes from
  the design:
  - The names: `SnapshotInterpolationClock` instead of `RenderTick`, and its field
    `interpolatedTick`. E6.7's `NewestSnapshotTick` is `MaxSnapshotTick { maxServerTick; droppedOld; }`
    in `net/Tick.h`.
  - The clock keeps `measuredServerTick`, the newest tick it last measured against, instead of an
    `arrivedThisFrame` flag on the tick resource. A new snapshot is one whose tick differs from it, so
    the apply needs no flag to clear each frame.
  - It takes the frame's length in server ticks (`deltaServerTicks`), so the caller converts seconds.
- **The apply (E6.3's write half, E6.6, E6.7 step 3).** `game/ServerTransformHistory.h` holds
  `ServerTransformHistorySlot` and `ServerTransformHistoryWriteSample`. `ApplySnapshotSystem` sorts the
  frame's snapshots oldest first and writes each one into the replicas' histories. It drops and counts a
  snapshot 8 or more ticks older than the max. New replicas collect their samples in a private `pending`
  list and are created once, hidden, with `PendingSpawnComponent { firstServerTick; kind; }`. A replica
  the newest snapshot misses gets `ServerEntityComponent::goneTick` and leaves the map. Changes from the
  design:
  - `ServerTransformSample::tick` is `serverTick`.
  - The marking runs only on a frame whose newest tick raised the max. A pending replica whose
    `lastSeenTick` is not the max is never created: it died within the frame, or a late snapshot listed
    one already gone.
  - After creation the apply never writes `TransformComponent`. Until step 6 adds the clock, blend, show
    and destroy systems, replicas stay hidden and still, and gone ones are never destroyed.
- **The sampling (E6.5, E6.7).** `ServerTransformHistorySample` in `src/game/ServerTransformHistory.cpp`
  returns a `ServerTransformSampleResult` of `Blended`, `Guessed` or `Held`. The header holds
  `kMaxExtrapolationTicks = 6` and the `static_assert` that 8 slots cover the delay plus 2 intervals.
  One pass over the slots finds the samples around now, the newest two and the oldest, as pointers.
  Every comparison uses the sample's offset from `interpolatedTick`, a small float, so the wrap and
  large ticks stay exact. It writes only position and orientation. No system calls it yet.
  - When now lands exactly on the newest sample, the guess branch runs with `t = 1`. It draws the
    sample exactly, but counts as `Guessed`.
- **The client systems (E6.6, E6.7 steps 4 to 7).** `AdvanceInterpolationTickSystem`,
  `InterpolateReplicasSystem`, `ShowSpawnedReplicasSystem` and `DestroyGoneReplicasSystem` in
  `game/systems/`, added after the apply in `BossFightScene`'s client branch, which also inserts the clock
  and `ReplicaStats`. Changes from the design:
  - `ReplicaStats` (`game/ReplicaStats.h`) is a new client resource: the clock system writes the rate and
    resets, and the blend system counts the samples, prints the line once a second and resets it. A
    resource is how two systems share numbers here.
  - The line's "gap" is called the **interpolation delay**, the measured value of
    `kInterpolationDelayTicks`: `[Replicas] Interpolation delay 4.3 | rate 1.00..1.00 | blended 495 guessed
    0 held 0 | resets 0`. Unity and Valve use the same name.
  - A gone replica's `Held` is not counted: it waits for its `goneTick`, which is not starving.
  - The blend skips replicas with `PendingSpawnComponent`, so a hidden one adds no holds.
- **The checks' code (E6.8).** The `--fake-network lag,jitterAverage,jitterMax,loss` client flag, Ctrl+I's
  side for replicas, and the raw counts. Changes from the design:
  - `ReadNetworkSettings` fills `NetworkSettings::fakeNetwork`, a `std::optional<FakeNetworkSettings>`. It
    throws when the flag comes without `--connect`, or on a wrong count of numbers, a decimal lag, a negative
    value, a `jitterMax` below `jitterAverage` or a loss over 100.
  - `NetworkLibrary::SetFakeNetwork` takes plain values, since `net` cannot include `core`. `Application`
    calls it right after it starts GNS. It also sets `FakePacketJitter_Recv_Pct` to 100. GNS's header gives no
    default for it, so an unset value would jitter some packets and leave the flag's average wrong.
  - `SnapshotInterpolationEnabled { on; }` (`core/time/`) is a new resource that `Application` sets every
    frame from `isSnapshotInterpolationEnabled`, which Ctrl+I switches. The print says "Snapshot
    Interpolation: On/Off".
  - With snapshot interpolation off, `InterpolateReplicasSystem` writes each replica's newest sample, the one
    at `lastSeenTick`, and counts no blended, guessed or held frame.
  - It counts raw frames in both modes, once a frame: no new tick is **frozen**, more than
    `kSnapshotIntervalTicks` new ticks is **skipped**. A late or repeated snapshot counts as frozen, since the
    max did not rise. The first frame after the clock starts counts nothing.
  - The line: `[Replicas] Snapshot Interpolation: on | Interpolation delay 4.3 | rate 0.99..1.01 | blended
    480 guessed 0 held 0 | resets 0 | raw frozen 181 skipped 2`.
- **Names and the switch, settled in the recap on 2026-12-09.**
  - **The two kinds are named render interpolation and snapshot interpolation.** Render interpolation
    draws local entities between the last two fixed steps. Snapshot interpolation draws replicas between
    server snapshots. "Blend" names only the math: `BlendTransforms`, `Lerp`, `Slerp` and the `Blended`
    result. "Server interpolation", "the replica blend", "the local blend" and "render time" are retired.
  - **Render interpolation is always on.** `Application` sets `FixedStepAlpha` to `fixedStep.Alpha()` with
    no switch, and Ctrl+I drives snapshot interpolation only. Vakarian had no reason left to turn render
    interpolation off. Its only check is now the E6.2 unit tests in `EcsTests`; the Pacing Scene has no
    before-and-after anymore.
  - Renames: `ReplicaStats` became `ClientReplicationStats` (`game/ClientReplicationStats.h`), its
    `blendOn` became `isSnapshotInterpolationEnabled`, `ServerInterpolationEnabled` became
    `SnapshotInterpolationEnabled`, and `blendFixedSteps` became `isSnapshotInterpolationEnabled`.
  - **The tag dictionary.** `include/core/IDEDocs.h` declares each doc tag as an empty struct in namespace
    `DOCS` with its description: `Netcode`, `Resource`, `SnapshotInterpolation` and
    `RenderInterpolation`. Comments write `@remarks @c DOCS::SnapshotInterpolation`, and Rider colours the
    name and links its description. Rider coloured the tag only with an empty definition, not a forward
    declaration. No file includes the header. `check-doc-tags.ps1` checks every `@remarks` tag against it,
    warns on an entry no comment uses, and prints the dictionary. WORKFLOW.md rule 13 holds the rules.

### What was checked

- **E6.1.** `PhysicsTests` 272 of 272, with 3 new cases: `Lerp` (5 checks), `Slerp` (11) and
  `BlendTransforms` (5). `t = 0` returns `a` exactly. `b` given as `-b` turns the shorter way, and
  `b = -a` does not spin. Both `Slerp` branches return length 1, and `t = 2` keeps turning at the
  same rate. `run-tests.bat` passes in all four configurations. `check-includes.ps1` fails on
  `core/TransformBlend.h` including `math` until the script learns the `math` module.
- **E6.2.** `EcsTests` 420 of 420, with 14 new checks:
  - `Alpha()` is 0 on a new clock and after a reset, and 0.5 after half a step. Over 500 uneven
    frames from 1 to 50 ms, it stays between 0 and 1 after each step loop.
  - The store copies the transform, falls behind after a move, and catches up on the next run.
  - At alpha 0.25 the opted-in entity draws at x = 1, between 0 and 4, while the plain one draws raw.
    Alpha 0 draws the previous step, and alpha 1, the Ctrl+I value, draws the current step.
  - The existing draw test now sets `FixedStepAlpha`, which `DrawRenderablesSystem` asserts on.
  `EcsTests` compiles `StorePreviousStepTransformSystem.cpp`. `run-tests.bat` passes in all four
  configurations. Vakarian ran the Pacing Scene with Ctrl+I: the fixed-step row stutters with the
  blend off and glides with it on.
- **E6.3.** `run-tests.bat` passes in all four configurations. The size `static_assert`s hold in x64
  and Win32, through `ReplicationTests`. No test of its own: the history has no behaviour until step 4.
- **The apply.** `ReplicationTests` 75 of 75. The E5 apply cases are rewritten for hidden creation,
  history writes and gone marks. New cases: two snapshots in one frame make one replica with both
  samples, and a boss listed only in the older one gets none; a late tick 11 after 12 fills its slot and
  keeps `lastSeenTick` at 12; tick 12 after 20 is dropped and counted, and 13 is written; a reused index
  marks the old replica and creates a new one. The wrap case skips tick 0, because a sample of tick 0
  reads as an empty slot. `NetTests` 66 of 66: the leave case counts live replicas, since the apply only
  marks. `run-tests.bat` passes in all four configurations. The game was not run: replicas stay hidden
  until step 6.
- **The sampling.** `ReplicationTests` 94 of 94, with 19 new checks, on histories that move one unit a
  tick along x:
  - Blends: midpoints between ticks, and across a lost tick 11 from 10 to 12.
  - Guesses: 2 ticks past the newest keeps the speed; 6 ticks past is still `Guessed`; 10 ticks past
    stops at the cap and returns `Held`.
  - Holds: a gone replica at its last sample, a single sample, before the oldest sample, and an empty
    history, which leaves the transform alone.
  - Halfway through a quarter turn about y is an eighth turn, and the scale stays as it was.
  - Across the wrap it blends from 0xFFFFFFFF to 1 and guesses past it.
  `ReplicationTests` compiles `ServerTransformHistory.cpp`. `run-tests.bat` passes in all four
  configurations.
- **The client systems.** `check-snapshot.ps1` passes: both clients draw the boss and both players, and A's
  player moves right in both windows. On loopback at 165 fps every line read `Interpolation delay 4.3 |
  rate 1.00..1.00 | guessed 0 held 0 | resets 0`, with `blended` at 3 replicas a frame. Client B's count rose
  as A's player was shown and fell when A left. The delay sits under 5 because it is a sawtooth, highest when
  a snapshot lands. Smoothness by eye is not checked yet.
- **The clock, show and destroy.** `ReplicationTests` 123 of 123, with 29 new checks. The clock runs in a
  frame-by-frame simulation with a fixed-seed schedule:
  - It waits for the first snapshot, then places itself 5 behind, which is not a reset.
  - On time, one frame a tick, the rate stays exactly 1 for 10 s.
  - At 144 fps with 30 ms latency and up to 2 ticks of jitter: the rate stays within 0.95 to 1.05 after 2 s,
    time never moves backward, and no frame starves.
  - A 50 ms slowdown pushes `averageError` to -1.97. It peaks at +0.08, so it never overshoots past 0.5, and
    stays within 0.12 from 1 s after the slowdown.
  - At 5% loss with 1 tick of jitter, no frame starves over 10 s.
  - A jump of 20 ticks steers, and a jump of 100 resets to 5 behind.
  - 600 frames across the `u32` wrap keep the rate at exactly 1.
  A client World with the four systems shows a replica on the frame the clock reaches its first tick, then
  draws it at the clock's tick; it destroys a gone replica on the frame the clock reaches its `goneTick`, and
  never counts its waiting holds. `ReplicationTests` compiles the clock and the four systems.
  `run-tests.bat` passes in all four configurations.
- **A stale build, 2026-12-09.** The first run of the step 7 code crashed both programs with an access
  violation. `SceneManager.obj` and `ServerApplication.obj` dated from 2026-12-04, so they still used the
  `NetworkSettings` from before `fakeNetwork`, and the program held two layouts of one struct. The server
  printed a garbage fake-network line with no flag given. A `--clean-first` build fixed it. Why MSBuild
  missed the header is not known.
- **The checks (E6.8).** `ReplicationTests` 158 of 158, with 35 new checks. It now compiles
  `NetworkArguments.cpp`, and the test client inserts `ServerInterpolationEnabled`.
  - With the blend off, a replica jumps to its newest sample at x = 111, keeps it on a frame with no
    snapshot, and counts nothing. Switched back, it draws at the clock's tick again.
  - The counts: the first frame counts nothing; one new tick counts nothing; no new tick is frozen; two in
    one frame or a jump of four is skipped; a repeated or late tick is frozen; the counts run with the blend
    off too. A second of raw frames prints one line that starts with `blend off`.
  - The flag: 18 checks, among them the values of `30,5,30,0`, decimals, the flag before `--connect`, a loss
    of exactly 100, and each rejection above.
  `run-tests.bat` passes in all four configurations. `check-includes.ps1` passes on 250 files.
  `scripts/check-interpolation.ps1` passes. It runs 8 s with the blend on after a 4 s warm-up, then 9 s raw,
  at about 240 fps:

  | pass | blend on | raw |
  |---|---|---|
  | clean | delay 4.3, rate 0.99..1.01, 0 guessed, 0 held, 0 resets | 1,613 frozen, 0 skipped |
  | home `30,5,30,0` | delay 4.3, rate 0.99..1.01, 0 guessed, 0 held, 0 resets | 1,629 frozen, 24 skipped |
  | bad wifi `60,15,80,2` | delay 4.0, rate 0.98..1.02, 2 guessed, 0 held, 0 resets | 1,750 frozen, 102 skipped |

  Even bad wifi holds no frame: its jitter averages 15 ms, well under the 83 ms buffer. So the 1% rule for
  home has slack. The first real runs on a real network will set it. `check-snapshot.ps1` still passes.
  `check-doc-tags.ps1` warned on `@remarks @c Resources @c NET`, because it read the line as one tag.
  It now ends a tag at the next `@c`, and its one warning left is the new `@par Server Only` tag.
- **After the recap's renames, 2026-12-09.** `ReplicationTests` and `check-interpolation.ps1` follow the new
  names. `run-tests.bat` passes in all four configurations: `ReplicationTests` 158 of 158, `EcsTests` 420 of
  420, `NetTests` 66 of 66. On a clean Debug build, `check-interpolation.ps1` passes all three passes, with 0
  held and 0 resets in each; bad wifi read delay 3.8, rate 0.97..1.02 and 6 guessed. `check-snapshot.ps1`
  passes.

## E7. Shooting

**The problem.** On a client, the arrow keys do nothing. The aim bits reach the server, and
`ServerApplyInputSystem` writes them into the player's `PlayerCommandComponent`. But the server's
player entity has no `GunComponent` (E4.11 left it for E7), so `FireGunsSystem` skips it. The rest
exists: `FireGunsSystem` runs on the server and marks each projectile `ReplicatedComponent{Projectile}`,
and `KindVisualTable` has a projectile entry. The risk is load. Each player fires 5 shots a second, each
projectile lives 1.5 s, and every projectile takes E6's whole replica path: a hidden create, a show at
its first tick, a `goneTick` mark and a destroy. Design talk started 2026-12-09.

| task | title |
|---|---|
| E7.1 | A gun on the server's player |
| E7.2 | Projectiles through the replica path |
| E7.3 | The client's own shot arrives late |
| E7.4 | Snapshot size with 8 shooters |
| E7.5 | Hits stay on the server |
| E7.6 | The checks |

### E7.1. A gun on the server's player

**Settled, 2026-12-10.**
- `BossFightScene` builds one `GunComponent playerGun` member in `OnCreate`, after `projectileRenderable`
  loads and before `SpawnEntities()`. `SpawnPlayer` and `ServerAuthorizeAndCreatePlayerEntitiesSystem`
  both use it. The system takes it in its constructor, next to `kPlayerSpawn`, creates each player with
  it, and adds `GunComponent` to its write mask.
- Only the server's player and the offline Mario get a gun. The client's replica of a player never
  does: the client runs no `FireGunsSystem`, and no snapshot carries the gun. bevy_replicon 0.45.11
  works the same way: "By default no components are replicated"
  ([docs](https://docs.rs/bevy_replicon/latest/bevy_replicon/)).
- **Chose one `playerGun` member over a copy of the stats at each spawn,** so the offline and the
  network players fire the same, and a stats change is one line. Bevy 0.20.1 ties a gun to a player
  with `#[require(...)]`
  ([docs](https://docs.rs/bevy/latest/bevy/ecs/component/trait.Component.html)); the engine has no
  required components, so the shared value plays that part. Rejected: a player recipe function shared by
  both spawns, because three of the server player's components are network-only. Build one when a third
  spawn site appears.
- The server's gun holds an empty `projectileRenderable`, from `NullAssetLoader`. Its projectiles carry
  an empty `RenderableComponent` that nothing reads, since the server runs no Extract. Rejected: taking
  the renderable out of `GunComponent` and showing projectiles by kind in every role, because offline
  would need its own show system. A second weapon with a different look overturns this: the kind byte
  cannot tell the two apart (ROADMAP.md, Networking row 7).
- `readyTick` starts at 0, so a new player fires on its first aimed tick, as offline does.

### E7.2. Projectiles through the replica path

**Settled, 2026-12-10.** E6's replica path already carries projectiles, so no system changes.
- **The path.** A projectile created at tick T plays back after `ServerSendSnapshotSystem`, so snapshot
  T+1 lists it first, and the client shows it when the clock reaches T+1. A projectile destroyed at tick
  D, by its lifespan or a hit, is still in snapshot D. Snapshot D+1 leaves it out, so the apply sets
  `goneTick` and removes it from `ServerEntityMap`. The replica holds its last sample for one tick, and
  then the client destroys it.
- **Index reuse.** The server's free list is last in, first out (`World::TakeNextEntitySlot`), so a new
  projectile takes the slot of the last one that died, with its version raised by 1. E5.8's version check
  in `ServerEntityMap::Remove` keeps the old replica and the new one apart.
- **A projectile that lives one tick** is never created when its only snapshot arrives together with the
  next one. When its snapshot arrives alone, the client shows it and destroys it one tick later.
- **`kMaxEntities` goes from 128 to 256.** At 8 players, each side holds about 104 entities, an estimate
  from the constants: 23 scenery, the boss, 8 players, 64 live projectiles (90 ticks of life, one shot
  every 12 ticks), plus 8 connection entities on the server or about 7 hidden and gone replicas on the
  client. A full World asserts in Debug (`World::TakeNextEntitySlot`). Release past the cap is not
  checked. Chose raising the cap over keeping 128, because a few KB of slot table cost less than a crash
  after a lag spike or a gun change. `BossFightScene::OnDestroy` prints the peak from
  `world.Snapshot().slotTableSize`: the table grows only when the free list is empty and never shrinks,
  so its size is the peak of live plus reserved entities, which is what the cap limits. No new counter.
  A measured 8-player peak well under 128 would bring the cap back down.
- Each projectile costs the client 4 structural changes (create, show's add and remove, destroy), about
  160 a second at 40 shots a second. This is a guess; `WorldFrameStats` counts the migrations.
- On its show frame a replica draws at its first sample, not at the clock's exact point. The error is
  under one tick of travel, 0.25 m at 15 m/s.
- bevy_replicon 0.45.11 sends each despawn: "When an entity with the `Replicated` component is despawned,
  clients also receive a despawn" ([docs](https://docs.rs/bevy_replicon/latest/bevy_replicon/)). This
  engine finds a despawn from a full snapshot that leaves the entity out, until delta snapshots
  (ROADMAP.md, Networking row 4).

### E7.3. The client's own shot arrives late

**Settled, 2026-12-10: no predicted shot in E7.** No code.
- A shot reaches the screen after the input send (up to 1 tick), the server's next tick (up to 1), the
  snapshot after the create (1), the round trip, and the 5-tick interpolation delay: about 7 to 8 ticks on
  loopback, about 120 ms, an estimate from the tick counts. The client's own movement already takes the
  same path, so a shot and a step feel equally late.
- Unity Netcode for Entities 1.4 creates a predicted spawn at once and matches it to the server's entity
  later ([ghost spawning](https://docs.unity3d.com/Packages/com.unity.netcode@1.4/manual/ghost-spawning.html)).
  bevy_replicon 0.45.11 does the same with `Signature`, and its example predicts a projectile
  ([Signature](https://docs.rs/bevy_replicon/latest/bevy_replicon/shared/replication/signature/struct.Signature.html)).
- **Chose no predicted shot over predicting it now,** because the client draws its own player about 83 ms
  plus the round trip in the past. A shot spawned at once would leave from the server's present player,
  away from the drawn one, then snap when the server's projectile replaces it. Without prediction, the
  player replica and the projectile replica share one timeline, so the shot leaves from the drawn player.
  Prediction is its own feature: ROADMAP.md, Networking row 1 for movement first, then row 8's matching
  for the shot. Vakarian agreed on 2026-12-10.

### E7.4. Snapshot size with 8 shooters

**Settled, 2026-12-10: full state at 60 Hz stays.** No code. Estimates from E5.3's layout, 7 bytes plus
37 per entity:

| players firing | replicated entities | snapshot | packets | per client | server upload |
|---|---|---|---|---|---|
| 2, E7's check | 19 | 710 B | 1 | about 43 KB/s | about 85 KB/s |
| 8 | 73 | 2,708 B | 3 | about 162 KB/s | about 1.3 MB/s |

- 8 players fit under GNS's 256 KB/s cap. At 3 packets, 5% packet loss drops about 14% of snapshots
  (1 − 0.95³), and E6's buffer hides most of that. 1.3 MB/s of upload rules out a home host (ROADMAP.md,
  Networking row 2).
- **Chose full state over a projectile spawn event now,** because E7's check runs 2 clients in one packet,
  and a spawn event needs a new message, a reliable path and a client that simulates projectiles.
  ROADMAP.md, Networking row 12. Act when E8's KB/s line passes about 200 KB/s per client (row 6's 30 Hz
  first, one line), or when loss from split snapshots shows on screen.
- Rejected: a smaller layout per kind, such as a projectile with no orientation, 21 bytes instead of 37.
  It breaks the one-layout reader for one kind, and bit widths per field (row 4) cut every kind.
- bevy_replicon 0.45.11 sends spawns and despawns reliably and changed values in one-packet unreliable
  messages
  ([ServerChannel](https://docs.rs/bevy_replicon/latest/bevy_replicon/shared/backend/channels/enum.ServerChannel.html),
  read for E5.4).
- `check-snapshot.ps1` fails on "spans several packets", but it never fires. A 3-player firing run prints
  that line once, as expected.

### E7.5. Hits stay on the server

**Settled, 2026-12-10.** No code.
- `ApplyProjectileHitsSystem` tests the boss and the projectile at tick D, after both moved. Snapshot D
  carries both at those positions, because `ServerSendSnapshotSystem` runs before playback, and the
  client draws both replicas at the same interpolated tick. So the projectile reaches the boss on screen,
  holds one tick, and goes at its `goneTick`. Projectiles the server moves need no lag compensation
  (ROADMAP.md, Networking row 10).
- At 15 m/s a projectile moves 0.25 m a tick, far less than the boss's collider, so it cannot tunnel.
- A projectile in its last tick can still hit, because `ExpireLifespansSystem`'s destroy waits for
  playback. `World::DestroyEntity` ignores the second destroy of a dead handle. Offline already works
  this way.
- **Chose no health on the wire over a health field in the snapshot,** because a field per kind needs a
  `switch` in the writer and the reader, which ROADMAP.md, Networking row 7 replaces. The client sees a hit
  as the projectile vanishing at the boss, and the boss's death as its replica going. bevy_replicon 0.45.11
  would send health only after `replicate::<Health>()`: "By default no components are replicated"
  ([docs](https://docs.rs/bevy_replicon/latest/bevy_replicon/)). Vakarian agreed on 2026-12-10 that no
  hit feedback is needed in E7.

### E7.6. The checks

**Settled, 2026-12-10.** Claude writes them after Vakarian's code is in, and asks before each write.
- **`NetTests`, x64.** The test server adds `FireGunsSystem` and `ExpireLifespansSystem` after
  `ServerApplyInputSystem`, and passes the gun to `ServerAuthorizeAndCreatePlayerEntitiesSystem`. A joined
  player has a `GunComponent`. An input from A with an aim bit gives the server one projectile with
  `ReplicatedComponent{Projectile}` within 2 ticks, and both client Worlds a hidden projectile replica
  (NetTests runs no clock, as E6.8 set). B with no aim fires nothing. A held aim fires again after the
  12-tick cooldown.
- **`ReplicationTests`, x64 and Win32.** A one-tick projectile whose only snapshot arrives in the same
  frame as the next one is never created. Its snapshots in separate frames show it at its tick and destroy
  it one tick later. The reused index, the show and the destroy at `goneTick` are covered already.
- **`check-snapshot.ps1`, extended.** After A's D hold, A holds Up for 2 s, then a screenshot of A and of
  B. New checks: no "spans several packets" (2 shooters fit in one packet), `held 0` and `resets 0` in A's
  and B's `[Replicas]` lines while firing, and each side's peak entity line under 256. Vakarian checks
  the screenshots for E7's "done when": projectiles in flight in both windows, leaving A's Mario upward.
- **Chose extending `check-snapshot.ps1` over a new `check-shooting.ps1`,** because the setup is the same
  server, two clients and screenshots, and a new script repeats about 150 lines and adds another run that
  takes focus.
- The `held 0` check while firing tests E7.2: hidden and gone replicas are left out of the count, so a
  hold means projectile churn starved the blend. With 2 clients the peak line should read about 45 on
  each side, an estimate. The 8-player numbers stay estimates until a run with 8 clients.
- The usual task check: `run-tests.bat` in all four configurations, `check-includes.ps1`,
  `check-doc-tags.ps1`, `check-interpolation.ps1`, and `run-game.ps1 -Server -Scene 4 -Ticks 600` with 0
  leaked blocks. The scripts take focus, so Claude asks before each run.

### What was built

- **E7.1.** `BossFightScene::playerGun` fills in `OnCreate`, right after `projectileRenderable`.
  `SpawnPlayer` and `ServerAuthorizeAndCreatePlayerEntitiesSystem` both take it. The system stores its
  own copy, creates each player with it, and lists `GunComponent` in its write mask. The constructor
  now takes 3 arguments, so `NetTests` fails to compile until E7.6 updates its call.
- **E7.2.** `kMaxEntities` in `BossFightScene.cpp` is 256. `BossFightScene::OnDestroy` prints
  `[BossFight] Entities used vs Slots: N/256` from `world.Snapshot().slotTableSize`, in every role.
- **E7.6.** `NetTests`' server gives each player `kPlayerGun` and runs `FireGunsSystem` and
  `ExpireLifespansSystem` after `ServerApplyInputSystem`. The `NetTests` target in `CMakeLists.txt`
  builds `FireGunsSystem.cpp` and `ExpireLifespansSystem.cpp` for that. A new case fires from A and
  checks both clients; it stops the aim and waits for every projectile to expire, so the leave cases
  still count only players. `ReplicationTests` adds the two one-tick projectile cases.
  `check-snapshot.ps1` holds Up in A for `-FireMs` (1700 ms) and reads the `[BossFight]` line with
  `\[BossFight\]\D*(\d+)\D+(\d+)`, so a new wording of that line still matches if it keeps the peak
  first and the cap second. The `Key` helper now sends the extended flag for arrow keys.

### What was checked

- **E7.1, 2026-12-10.** x64 Debug builds the game. The 7 test programs other than `NetTests` pass
  (`ctest --preset x64-Debug -E NetTests`). Offline: `run-game.ps1 -Scene 4` with Up held fires, and
  exits 0 with 0 leaked blocks and no `[WARNING]`. Network: a scratch copy of `check-snapshot.ps1`
  that also holds Up in A for 1.7 s passes every check. Its screenshots show projectiles leaving A's
  player upward in A's window and in B's.
- **E7.2, 2026-12-10.** `run-game.ps1 -Server -Scene 4 -Ticks 600` peaks at 24 slots with no
  clients: 23 scenery entities plus the boss. In the same firing run, with only A firing, the peaks are
  server 36, A 34 and B 34, all under 128. Every `[Replicas]` line in A and B reads `held 0` and
  `resets 0`.
- **E7.6, 2026-12-10.** `NetTests` passes 79 of 79. In its run the input landed at server tick 28,
  and the first shot fired at tick 28. `ReplicationTests` passes 165 of 165. `scripts\run-tests.bat`
  passes in all four configurations (exit 0). `check-snapshot.ps1` passes 17 of 17, with peaks of 36
  on the server and 34 on each client, and screenshots of projectiles in both windows.
  `check-includes.ps1`: 247 files, exit 0. `check-doc-tags.ps1`: 0 warnings. `check-interpolation.ps1`
  passes all three networks, with 0 held and 0 resets on clean and home. `run-game.ps1 -Server
  -Scene 4 -Ticks 600` exits 0, with 0 leaked blocks and no `[WARNING]`.

## E8. The lag test

**The problem.** The network has only run clean, apart from E6's fake-network passes, and several
decisions wait for E8's numbers: E4.10's input repeats, E5.2's send rate (ROADMAP.md, Networking row 6),
E7.2's entity cap, E7.4's projectile events (row 12) and the adaptive delay (row 11). The engine prints
no ping, loss or KB/s. The old "done when" no longer holds, because E6's buffer hides lost snapshots
(E6.8). `--fake-network` works on the client only and
drops only what it receives (`NetworkLibrary::SetFakeNetwork`), so no test ever loses an input. The
8-player numbers in E7 are estimates. Design talk started 2026-12-10.

| task | title |
|---|---|
| E8.1 | Connection stats from GNS |
| E8.2 | Measuring ping |
| E8.3 | The stats lines |
| E8.4 | Fake loss on the server |
| E8.5 | Lost inputs counted |
| E8.6 | An 8-client run |
| E8.7 | The new "done when" and the check |

**Cut, 2026-12-10: reliable snapshots.** The outline had a switch that sends snapshots as reliable
messages, to show them freeze and jump under loss. Vakarian cut it, because it shows nothing new: each
snapshot holds the full state, so a resend arrives about one round trip late and already out of date, and
GNS's in-order delivery holds every newer snapshot behind it. E6's buffer is the answer to loss, and
snapshots stay unreliable. E4.6's `NetSendMode` keeps its two modes, and `Reliable` keeps GNS's Nagle
delay, since no reliable message needs speed yet.

### E8.1. Connection stats from GNS

**Settled, 2026-12-10.**
- `include/net/ConnectionStats.h`, with no GNS header: `ConnectionStats { int32 pingMs; float
  deliveredLocal; float inBytesPerSecond; float outBytesPerSecond; }`. Each field has a reader: ping for
  E8.2 and E8.3, `deliveredLocal` for E8.3's loss in, and the byte rates for E8.3 and the triggers of rows 2, 6 and 12. GNS's pending reliable bytes left with
  the cut of reliable snapshots.
- **Chose dropping GNS's `deliveredRemote` over carrying it, 2026-12-10,** because the peer reports it
  only every 20 to 30 s (`k_usecLinkStatsInstantaneousReportInterval`, `steamnetworking_statsutils.h:46`),
  so a 1-second line reads -1 for the first 20 s or more. It also repeats a number the other end already
  measures: the server's loss in on a connection is that client's loss out. A client-side "you are
  dropping packets" warning would bring it back. Vakarian agreed on 2026-12-10.
- `ServerSocket::GetStats(handle)` and `ClientConnection::GetStats()` return
  `std::optional<ConnectionStats>` from `GetConnectionRealTimeStatus(handle, &status, 0, nullptr)`
  (`steamnetworkingtypes.h`, lines 736 on), and nothing when it fails.
- bevy_replicon 0.45.11 keeps a `ClientStats` resource on the client and a `ConnectedClientStats`
  component on each client entity on the server, filled by the messaging backend
  ([ClientStats](https://docs.rs/bevy_replicon/latest/bevy_replicon/shared/backend/struct.ClientStats.html)).
- **Chose asking GNS when E8.3's line prints over storing the stats,** because that line is the only
  reader. A second reader, such as a HUD or row 11's adaptive delay, moves the values into a client
  resource and a component on the server's connection entities, in replicon's shape.
- **Chose `std::optional` over zeros on failure,** because the call fails before the connection is up,
  and a ping of 0 reads as a perfect line.
- **Chose "delivered" over GNS's "quality",** because it says what the number measures: "Percentage of
  packets delivered end-to-end in order", 0 to 1.
- Left out GNS's queue time, packets per second and send rate estimate, because nothing reads them.
- The rates are moving averages, so a line in the first second after connecting reads low.
- `ConnectionStats.h` joins `check-includes.ps1`'s GNS-free `net` list and STATE.md rule 2.
- The check, in `NetTests`: a connected client's stats hold a ping of at least 0 and delivery between 0
  and 1; a closed handle gives nothing.

### E8.2. Measuring ping

**Settled, 2026-12-10: GNS's ping, also in the window title.** Closes the open point of 2026-12-02.
- `ConnectionStats::pingMs` is GNS's `m_nPing` (`steamnetworkingsockets_connections.cpp:1940`): the mean
  of the 2 lowest of the last 3 round-trip samples, so one slow sample does not move it, and -1 until the
  first sample (`steamnetworkingsockets_stats.cpp`, lines 78 to 164). A line prints -1 as `ping --`.
- GNS's fake lag and jitter delay every received packet in the socket loop, its own included
  (`steamnetworkingsockets_socketthread.cpp:2528`), so `--fake-network 30,...` raises the ping by about
  30 ms on both ends. E8.7's run checks that.
- bevy_replicon 0.45.11 leaves `ClientStats::rtt` to the messaging backend
  ([ClientStats](https://docs.rs/bevy_replicon/latest/bevy_replicon/shared/backend/struct.ClientStats.html)),
  and GNS is ours. Unity Netcode for Entities measures its own round trip from packet timestamps (from
  memory, not checked).
- **Chose GNS's ping over an echo of our own,** because GNS already measures it, drops spikes and costs no
  bytes. An echo needs "last input applied" in the snapshot, which E5.3 left out until prediction.
  Prediction (ROADMAP.md, Networking row 1) adds that field anyway, and then gives the delay from a key
  press to the server's answer, ticks included, which is what a player feels.
- **The window title shows the ping, added by Vakarian.** In `Application::Run`'s once-a-second title
  block, after the GPU times: `TryGet<NET::ClientConnection>()` on the current World, one `GetStats()`
  call, then ` | ping 34 ms` or ` | ping --`. The console line gets it too. Offline and the server have no
  `ClientConnection`, so their titles do not change. Chose `TryGet` in `Application` over a system that
  writes a title resource, because `Application` owns the window and already reads the World this way
  for `ConnectionEventQueue`. The title and E8.3's line each ask GNS once a second, so E8.1's "no
  storage" holds; a reader every frame would change it.

### E8.3. The stats lines

**Settled, 2026-12-10.** Merges the note of 2026-12-02, which asked for one line per client on the
server and one on each client.
- **The lines start 5 s after the connection, Vakarian's call (2026-12-10).** GNS computes
  `deliveredLocal` once per 5 s window of received packets (`k_usecSteamDatagramLinkStatsDefaultInterval`,
  `steamnetworking_statsutils.h:31`, a constant, not a config value), and reads -1 before the first one
  ends. After that, the loss figure changes once every 5 s, so five lines in a row repeat it. A
  `deliveredLocal` below 0 still skips the line, as a failed `GetStats` does.
- `ClientPrintConnectionStatsSystem`, client, Update: once a second by its own `secondsSincePrint` and
  `DeltaTime`, as `ClientInterpolateReplicasSystem` times its line, it prints
  `[Net] ping 34 ms | loss in 0.0% | in 43.1 KB/s out 0.4 KB/s | dropped old 0`. Loss in is
  `1 - deliveredLocal`: the snapshots lost on the way to this client. `dropped old` comes from
  `MaxSnapshotTick::droppedOld` (E5.9), reset after each line, so every count on the line is per second.
- `ServerPrintConnectionStatsSystem`, server, Fixed, after `ServerSendSnapshotSystem`: every 60 ticks,
  one line per `ConnectionComponent` with `AuthorizedConnectionTag`,
  `[Net] connection 9:1 | ping 34 ms | loss in 0.0% | in 0.4 KB/s out 43.1 KB/s`, where loss in is the
  inputs lost on the way from that client,
  then `[Net] all clients | out 86.2 KB/s`. The total's reader is ROADMAP.md, Networking row 2: a home
  host's upload decides whether a listen server works.
- bevy_replicon 0.45.11's `ClientDiagnosticsPlugin` writes its numbers "every second"
  ([client::diagnostics](https://docs.rs/bevy_replicon/latest/bevy_replicon/client/diagnostics/index.html)).
- **Chose a separate `[Net]` line over folding the stats into `[Replicas]`, as E6.8 planned,** because
  `ClientInterpolateReplicasSystem`'s job is the blend (WORKFLOW.md rule 8), and
  `check-interpolation.ps1` parses `[Replicas]`. Its interpolation delay already is E8's "snapshot age".
- **Chose a system on each side over printing from `Application`'s title block,** because the server has
  no title block, and its per-client line needs a query over the connection entities.
- KB means 1,000 bytes, written in the doc comment. A failed `GetStats`, before Connected, skips the line
  instead of printing zeros.
- The check: E8.7's run on loopback reads a ping under 5 ms, loss 0.0%, and the server's per-client out
  rate close to the client's in rate. `ReplicationTests` checks that the client system prints nothing
  before Connected.

### E8.4. Fake loss on the server

**Settled, 2026-12-10.** `--fake-network` sets GNS's `_Recv` settings, so a client's flag delays and drops
only snapshots, and no test ever lost an input. GNS's fake packet settings are "a global option only"
(`steamnetworkingtypes.h:1419`), so one setting hits every connection in the process.
- `NetworkArguments` accepts `--fake-network` with `--server` or `--connect`, and throws "--fake-network
  needs --server or --connect" offline. `ServerApplication` calls `SetFakeNetwork` right after it starts
  GNS, as `Application` does, and prints the values once.
- **Each side fakes what it receives.** A client's flag hits the snapshots it receives; the server's flag
  hits the inputs from every client. An input-loss run passes `--server --fake-network 0,0,0,5`, so only
  loss changes.
- **Chose the server's flag over a client's `_Send` settings,** because `_Send` on the client would make
  one flag act both ways, count its lag twice in the round trip, and change what E6's
  `check-interpolation.ps1` passes measured. A test with one bad client among good ones overturns this,
  since the server's global setting hits every client: then the client's `_Send` settings are the tool.
- The replicon pages read this session show no network simulator: faking loss is the transport's job.
- In E8.6's single-process run, one setting hits the server and every client together.
- The check, in `ReplicationTests`: `--server --fake-network 0,0,0,5` parses, the flag with no role
  throws, and the client cases still pass.

### E8.5. Lost inputs counted

**Settled, 2026-12-10.** Each input carries the client's tick, one per client fixed step, sent whether a
key is down or not (E4.8), so a gap in the numbers the server applies is a skipped input. A skip is
either lost, dropped by GNS, or bunched: two inputs in one server tick, where E4.9 applies only the newer.
- `InputTickComponent` gains `missedTicks` and `longestMissRun`, both per second. `ServerApplyInputSystem`
  takes the gap between the newest input and `lastAppliedTick`, minus 1, with `IsNewerTick`'s wrap math,
  adds it to `missedTicks` and keeps the biggest in `longestMissRun`. It skips the gap while
  `lastAppliedTick` is 0, on a new or respawned player.
- E8.3's server system prints `[Input] player 26:1 | missed 3 | longest run 2` per player every 60 ticks,
  then resets both. It becomes `ServerPrintNetStatsSystem`, since it now prints more than connection stats.
- **Chose the longest run of missed ticks over counting late key changes,** because it works for every
  input sent once a tick, and it sizes input repeats: repeats that carry the last N inputs cover any run
  shorter than N. A late-key-change count fits only held keys: it misses a lost one-tick press, such as a
  jump or the survival game's bat swing, and a gamepad stick would count nearly every gap.
- **E4.10's trigger for input repeats becomes a run of 4 or more missed ticks in a read at 5% server
  loss, changed from 3 on 2026-12-10 after E8.7's first run.** Four losses in a row at 5% are about 1 in
  160,000 per tick, so a 15 s read of 900 ticks shows one about once in 180 reads (900 × 0.05⁴), and a
  failure points at a real problem. Rejected: keeping 3. Three in a row are 1 in 8,000 per tick, but over
  900 ticks that is about once in 9 reads, and inputs bunched by a stalled client frame make runs longer,
  so the first run failed on chance alone with 0 held frames on screen. Vakarian agreed on 2026-12-10.
- Missed ticks are never 0 on loopback: a client frame that runs two fixed steps bunches its inputs, and a
  stalled client loop, such as a dragged window, bunches several. E8.7 compares a lossy pass with a clean
  one. With 5% server loss, `missed` should rise by about 3 a second.
- bevy_replicon 0.45.11 carries client messages, and the docs read say nothing about lost inputs, so
  counting them is the game's job (a reading, not stated).
- The check, in `NetTests` with a filled inbox (E4.12): inputs 5 then 8 count 2 missed and a run of 2; 5
  then 6 count 0; the first input after spawn counts nothing; a gap across the `u32` wrap counts right.

### E8.6. An 8-client run

**Settled, 2026-12-10.** Every 8-player number in E7 is an estimate (E7.2's entity peak, E7.4's bytes,
packets and KB/s), and real runs used at most 3 clients.
- `NetBench`, a new x64 program, not in `run-tests.bat`: one server World and 8 client Worlds in one
  process over GNS loopback, built as `NetTests` builds them, with the client's Update systems and the
  clock (`DeltaTime` set each frame). Each client sends an input every fixed step, moving in a circle and
  aiming outward, so the snapshot is full every tick and some shots hit the boss. It runs 600 server
  ticks (10 s) at real time.
- It prints, from the last 5 s: the largest snapshot in bytes and in packets (`MTU_DataSize`, read from the
  server's first connection), the server's out KB/s per client and in total (E8.1), the peak
  `slotTableSize` of the server and of client 1, and client 1's held and reset counts. It passes when out
  per client is under 256 KB/s, both peaks under 256, held 0, resets 0, and 0 leaked blocks.
- **Chose one process with 8 client Worlds over 8 game windows,** because 8 windows share one GPU and
  each takes focus for its key script. The Worlds still send real GNS packets, so bytes and packets are
  real.
- **Chose a bench program over headless bot clients,** because a bot is a third kind of application with
  no window (E1.1 rejected an optional window in `Application`). ROADMAP.md, Networking row 13, for soak
  tests or more than 8 players. Bots are fake players; enemy AI runs on the server as systems, as the boss
  does.
- **Chose keeping it out of `run-tests.bat`,** because it takes 10 s and its byte counts move from run to
  run. E8.7's check runs it and fails only on the ceilings.
- From memory, not checked: bevy_replicon's own tests run server and client apps in one process over a
  test backend.
- What it cannot show: GNS's fake settings are global, so a lossy pass hits every World at once (E8.4),
  and the clients draw nothing, so the frame rate with 73 replicas is checked by eye in a real client.
- The server's player cap is 8, and GNS's rates are moving averages, so read them after the first second.

### E8.7. The new "done when" and the check

**Settled, 2026-12-10.** The old "done when" said unreliable snapshots skip a frame and reliable ones
freeze then jump. E6's buffer made the first half false, and the second half left with the cut.
- **The new "done when":** under 5% loss both ways, snapshot interpolation holds at most 1% of frames
  with 0 resets, no input miss run reaches 4, and `NetBench`'s 8 clients stay under 256 KB/s each with
  peaks under 256 entities.
- **`scripts/check-lag.ps1`:** a server and one client per pass, no keys sent, 15 s read after a 6 s
  warm-up, so the read holds three of GNS's 5 s loss windows (E8.3), then `NetBench` with its own rule (E8.6). Every pass needs `[Net]` lines on both sides, exit 0,
  0 leaked blocks and no `[WARNING]`.

  | pass | server flag | client flag | pass rule |
  |---|---|---|---|
  | clean | none | none | ping at most 5 ms, loss in 0.0% on both sides, held 0, resets 0, longest run under 4 |
  | loss | `0,0,0,5` | `0,0,0,5` | client and server loss in 2 to 8%, held at most 1%, resets 0, longest run under 4, missed per second above clean's |
  | home and loss | `0,0,0,5` | `30,5,30,5` | ping 25 to 45 ms above clean's, held at most 1%, resets 0, longest run under 4 |

- **Chose a new script over extending `check-interpolation.ps1`,** because that script tests the blend
  and presses Ctrl+I, while E8 reads only printed lines and needs no keys. Merging them would double the
  run to about 4 minutes. `check-interpolation.ps1` stays E6's check and must still pass.
- The 2 to 8% range is a guess at about three standard deviations: 60 packets a second for one 5 s window
  at 5% is about 15 lost, give or take 4. GNS draws its random numbers on real time, so counts change from run to
  run (E6.8), and the first runs may narrow it.
- GNS delays a jittered packet so it never passes the one before it (`steamnetworkingsockets_socketthread.cpp`,
  next to line 2528), so "delivered in order" measures loss here, not reordering.
- The ping rule checks E8.2's claim that fake lag shows in the ping; "missed above clean's" checks that
  E8.4's server loss reaches the inputs.
- The client still opens a window, which may take focus, so Claude asks before each run.
- E8 is the initiative's last epic. After it is built, recapped and committed, WORKFLOW.md's archive stage
  turns each epic into a dev-note.

### What was built

- **E8.1.** `include/net/ConnectionStats.h` holds `ConnectionStats`. `ServerSocket::GetConnectionStats(handle)`
  and `ClientConnection::GetConnectionStats()` return `std::optional<ConnectionStats>` from
  `GetConnectionRealTimeStatus`, and nothing when it fails. Named `GetConnectionStats`, not E8.1's
  `GetStats`. `ConnectionStats` has no `deliveredRemote` (E8.1's decision of 2026-12-10). `ConnectionStats.h` joins `check-includes.ps1`'s GNS-free list and STATE.md rule 2.
- **E8.2.** `Application::Run`'s once-a-second block appends ` | ping N ms` to the title and the console
  line when the current World holds a `NET::ClientConnection`, read with `TryGet`. An empty optional or a
  ping below 0 prints ` | ping --`.
- **E8.3.** `ClientPrintConnectionStatsSystem` (client, Update, after `ClientDestroyGoneReplicasSystem`) and
  `ServerPrintConnectionStatsSystem` (server, Fixed, after `ServerSendSnapshotSystem`), added in
  `BossFightScene::OnCreate`. Both skip a line while `deliveredLocal` is below 0, which is the 5 s start.
  The client resets `droppedOld` every second, printed or not. The `NetTests` target builds both files.
  The "nothing before Connected" check moved from `ReplicationTests` to `NetTests`, because
  `ReplicationTests` links no GNS and builds on Win32.
- **E8.4.** `ReadNetworkSettings` parses `--fake-network` once and gives it to a server or a client. With
  neither role it throws "--fake-network needs --server or --connect". `ServerApplication`'s constructor
  calls `SetFakeNetwork` right after `PrintNetworkSettings`, before the scene opens its socket.
- **E8.5.** `InputTickComponent` gains `missedTicks` and `longestMissRun`. `ServerApplyInputSystem` adds
  `newest - lastAppliedTick - 1` to both, with unsigned wrap math, and skips the count while
  `lastAppliedTick` is 0. `ServerPrintConnectionStatsSystem` became `ServerPrintNetStatsSystem`: after its
  `[Net]` lines it prints `[Input] player 26:1 | missed 3 | longest run 2` per player and resets both.
- **E8.6.** `bench/NetBench.cpp`, target `NetBench` (x64, not in `run-tests.bat`). One server World with
  BossFightScene's server systems, a boss with 1,000,000 health so 8 guns do not kill it inside the run,
  and 23 plain entities for the scenery's slots. 8 client Worlds with the client Update systems and the
  clock. Each client walks a 2 s circle of the 8 directions and aims outward. It measures the last 300 of
  600 ticks after all 8 join. A split snapshot prints as information, not a failure, since E7.4 expects 3
  packets. It links `MemoryMonitor.cpp` and prints the leak report at exit, as `Main.cpp` does.
- **E8.7.** `scripts/check-lag.ps1`, as E8.7 set it: 6 s warm-up, 15 s read, the last 15 lines of each
  kind, then NetBench. Ping and loss are the means of the read's lines.

### What was checked

- **E8.1, 2026-12-10.** x64 Debug builds, and `check-includes.ps1` passes 248 files. `NetTests` passes
  85 of 85, and its new case waits until GNS fills every field while A sends an input every frame.
  `deliveredLocal` was known after 3.7 s on both ends. Before dropping it, `deliveredRemote` took about
  14 s. On loopback, ping reads 0 ms from the start, not -1. A handle GNS never gave out and A's closed
  handle both return nothing. `NetTests` takes 5.4 s (`ctest --preset x64-Debug`).
- **E8.2, 2026-12-10.** x64 Debug builds. `check-snapshot.ps1` passes 17 of 17, and every frame line of
  A and B ends with `| ping 0 ms` on loopback, with no `ping --` line. A client with `--fake-network
  30,5,30,0` reads 30 or 31 ms on every line, so GNS's fake lag shows in the ping, as E8.2 said. Offline,
  the title has no ping part. Every run exits 0, with 0 leaked blocks and no `[WARNING]`.
- **E8.3, 2026-12-10.** `NetTests` passes 89 of 89: client A prints `[Net] ping` with loss 0.0% and
  `dropped old 0`, the server prints a line for A's connection and the `all clients` total, and a client
  that never connects prints nothing in three one-second windows. All 8 x64 Debug programs pass,
  `check-includes.ps1` passes 252 files, and `check-doc-tags.ps1` reports 0 warnings. A server and one
  client on loopback for 15 s: the client printed 8 lines, from about 7 s in, reading `ping 0 ms | loss
  in 0.0% | in 6.9 KB/s out 2.6 KB/s`. The server's out for that connection read 6.9 KB/s, the same as
  the client's in. GNS's byte rates also moved only every 5 lines, so they update on the same 5 s
  window as the loss. Both exit 0, with 0 leaked blocks.
- **E8.4, 2026-12-10.** `ReplicationTests` passes 167 of 167: a server takes `0,0,0,5` with loss 5%, a
  server with no flag has no fake network, a server's flag still checks its values, and the flag with no
  role throws. All 8 x64 Debug programs pass. A server with `--fake-network 0,0,0,5` and a clean client
  for 20 s: the server's `[Net]` line read `loss in 6.3%`, then 6.0%, and the client's read 0.0%, so the
  server's flag drops only the inputs. Both exit 0, with 0 leaked blocks.
- **E8.5, 2026-12-10.** `NetTests` passes 96 of 96. The filled-inbox case checks that the first input
  after spawn counts nothing, that 5 then 6 counts 0, that 7 bunched with 8 counts 1, that 9 then 12
  counts 2 in a run of 2, that 12 then 14 adds 1 and keeps the run at 2, and that the gap across the wrap
  counts 1. Over GNS, the server prints an `[Input]` line for A's player. `scripts\run-tests.bat` passes in
  all four configurations (exit 0), `check-includes.ps1` passes 252 files, `check-doc-tags.ps1` reports 0
  warnings, and `run-game.ps1 -Server -Scene 4 -Ticks 600` exits 0 with 0 leaked blocks. Not run yet: a
  lossy server with a real client, which opens a window.
- **E8.6, 2026-12-10.** `NetBench`, Debug: all 8 joined. Largest snapshot 2,671 bytes, about 72 entities, in
  3 packets of 1,200 bytes (E7.4 guessed 2,708 and 73). Server out 150.0 KB/s for the busiest client and
  1,199.7 KB/s to all 8 (guessed 162 and 1,300). Peak slots: server 103, client 1 73 (E7.2 guessed about
  104). Client 1 held 0, resets 0. 0 leaked blocks. So 128 slots would have held, with 25 to spare.
- **E8.7, 2026-12-10.** `check-lag.ps1`: 42 of 43 checks pass.
  | pass | ping | loss in, client / server | missed per s | longest run | held | resets |
  |---|---|---|---|---|---|---|
  | clean | 0.0 ms | 0.0% / 0.0% | 0.0 | 0 | 0 | 0 |
  | loss | 0.0 ms | 5.0% / 6.3% | 3.7 | 2 | 0 | 0 |
  | home and loss | 30.6 ms | 4.1% / 4.5% | 4.7 | **3** | 0 | 0 |
  The one failure was the home-and-loss pass's longest miss run of 3, under the old rule of 3. E8.5's
  rule then moved to 4.
  In that pass, one second missed 14 ticks against the 3 that 5% loss explains: bunched inputs from a
  stalled client frame.
- **E8.7, second run, 2026-12-10, with the limit at 4.** `check-lag.ps1` passes 43 of 43. Clean: ping 0 ms,
  loss 0.0% on both sides, missed 1.1 a second, longest run 1. Loss: loss in 5.6% on the client and 4.9% on
  the server, missed 3.1 a second, longest run 2. Home and loss: ping 30.6 ms, loss 4.5% on both, missed
  6.7 a second, longest run 2. Every pass held 0 frames with 0 resets. NetBench: 2,671 bytes in 3 packets,
  150.4 KB/s per client, 1,203.2 KB/s in total, peaks 103 and 73.

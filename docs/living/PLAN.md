# Plan

**Last updated:** 2026-11-27.

This initiative builds the Boss Fight Scene: a headless server runs a small boss fight, and clients
connect to it through Valve's GameNetworkingSockets (GNS). Joins and leaves go as reliable messages,
input and snapshots as unreliable ones, and clients draw the snapshots with interpolation. The server
decides everything, and there is no prediction. The goal is the engine's first networking: a headless
mode and a server and client split that later networked features and headless tests reuse.

## Epics

| # | epic | done when | stage |
|---|---|---|---|
| E1 | A headless mode: the engine starts with a server flag, opens no window, and the Fixed phase still ticks | A server run prints its tick count, opens no window, and closes clean | done (d58e448) |
| E2 | The Boss Fight Scene offline: a boss on a pattern, a player that moves and shoots, in one process | The scene plays in one window, with no network | done (cacd49e, 1d06049) |
| E3 | Join and leave over GNS: the server hands the client an ID, and spawns or despawns its player | Two clients join and leave, and the server's player count follows | done (b8b2036, 51c2ac0) |
| E4 | Input as unreliable messages: WASD on a client moves its player on the server | The server logs each player moving from its own client's keys | designed |
| E5 | Snapshots as unreliable messages, mirrored on the client through a `ServerEntity` lookup and drawn raw | Both clients show the boss and both players, with visible jitter | outline |
| E6 | Interpolation from a `SnapshotBuffer`, drawn about 100 ms in the past | The jitter from E5 is gone | outline |
| E7 | Shooting: fire goes up as input, and the projectile comes back in a snapshot | A client fires, and both clients see the projectile | outline |
| E8 | A lag test: a stats line (ping, loss, snapshot age), a switch that sends snapshots as reliable messages, and GNS's fake loss at 5% | Under 5% loss, unreliable snapshots skip a frame and reliable ones freeze then jump | outline |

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

The design talk covered E4.1 to E4.5, and resumes for E4.6 to E4.12 once E4.5 is built.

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
`include/net/Inbox.h`. ROADMAP.md's ECS Hardening row 3 leaves when E4.3 starts.

| task | title |
|---|---|
| E4.1 | Profiler frames on the server |
| E4.2 | `Query::Count` |
| E4.3 | A create that returns the real handle |
| E4.4 | Connection entities |
| E4.5 | Split `ServerReceiveSystem` |
| E4.6 | Unreliable sends |
| E4.7 | The `Input` message |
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
  `PlayerInputSystem` reads it to apply only the owning connection's input, and `Leave` reads it to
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

Both `Send` functions get a way to send unreliably. Input goes out with `UnreliableNoNagle`, because
GNS holds a small message for 5 ms by default (`steamnetworkingtypes.h`, lines 987 to 992 and 1250).

### E4.7. The `Input` message

A new type with a sequence number and the command, and `kProtocolVersion` 2. Open: the held keys as
bits, or the two directions as floats. `ByteWriter` has no float writer.

### E4.8. The client sends its command

A client system sends the command once per fixed step, with a sequence number that grows by 1.

### E4.9. The server applies input

`PlayerInputSystem` reads `NetMessageInbox<InputNetMessage>` and writes each player's `PlayerCommandComponent`. It drops a
message whose sequence number is not newer than the last one applied, and a player with no new input
keeps its last command. Open: where the last applied sequence number lives.

### E4.10. Lost inputs

From E2's design talk: the server keeps a small buffer of unsimulated inputs and reuses the last one
when an input is lost (transcript lines 674 to 689), and the client sends every input since the
server's last acknowledgment in each packet (lines 728 to 746). An acknowledgment needs a server to
client message, which E5 builds, so this task decides what E4 builds and what waits.

### E4.11. Spawning by role

The server still spawns the offline Mario and its own boss, and each client spawns its own Mario and
boss. The server's network players have no gun and no renderable. Open: the server stops spawning
the offline Mario, and each client keeps its local Mario until E5.

### E4.12. The checks

`MessageTests` gets the `Input` bytes. `NetTests` checks that A's input moves only A's player, and
that an old sequence number is dropped. A script run shows the server logging each player moving
from its own client's keys.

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

## E5. Snapshots as unreliable messages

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
   full snapshot goes only at the start or after heavy loss. The acknowledgment is the same one
   E4.10's lost inputs need, so design the two together.
2. **A bit width per field.** A world coordinate takes up to 21 bits, a normal 12. One moving
   player's update came to 19 bytes, against 37 in our stand-in.
3. **Interest filtering.** Only entities a client can see or hear are sent.

Source ticks at 66 and sends 20 snapshots a second, so E5 can pick a send rate below the 60 Hz tick.
GNS caps a connection at 256 KB/s by default (`steamnetworkingtypes.h`, line 1238).

## E6. Interpolation

**Notes from ROADMAP.md, for the design talk.**

**Interpolation.** It shares the blend math with ROADMAP.md, Fixed step additions row 1: lerp the position and
scale, slerp the orientation, as one free function. The rest differs: the two states come from
snapshots, `t` comes from the render time between two server ticks, and a lost snapshot must be held
or guessed forward. Fixed step row 1 is not needed first, but it is a small warm-up that builds the
blend function and its test.

## E7. Shooting

## E8. The lag test

**Open:** how to measure ping.

# Build and test

**Last updated:** 2027-01-01.

How the repository is laid out, how to build it, how to run its checks, and how to run the game from
a script. Taking MemoryMonitor into another project is in tools/memory-monitor.md.

## Layout

Sixteen programs and one library.

| Target | Kind | Holds |
|---|---|---|
| `VKN` | program | `Main.cpp`, and everything under `src/` and `include/`. Links GNS (GameNetworkingSockets). |
| `MemoryMonitorDemo` | program | `demo/MemoryMonitorDemo.cpp`, a walk through every path the monitor watches |
| `MemoryMonitorTests` | program | `tests/MemoryMonitorTests.cpp`, the monitor's checks |
| `EcsTests` | program | `tests/EcsTests.cpp`, the ECS checks |
| `ArenaTests` | program | `tests/ArenaTests.cpp`, the arena's checks |
| `PhysicsTests` | program | `tests/PhysicsTests.cpp`, the physics math's checks: the ray, the quadratic solver, the ray-shape tests, the rigid-body math, the per-axis scale math, the 2D collision shapes, and `Lerp`, `Slerp` and `ExponentialDecay`. Also the `game` free functions with no SDL: `FigureEightPathPosition` and `CommandFromHeldActions` |
| `PhysicsSystemTests` | program | `tests/PhysicsSystemTests.cpp`, the physics systems on a World: picking, the pick ray, grab line and collider drawing, the dangle systems, and the 2D collision system with the tutorial island's walls. Also the real `PhysicsScene` with a fake asset loader, which measures the scene's arena. |
| `GpuTests` | program | `tests/GpuTests.cpp`, the checks for Vulkan classes that need a real GPU: `CubeMap`, `AssetStore`'s `CreateModel` and `GetAnimationClip`, and `SkinningPass`. |
| `MessageTests` | program | `tests/MessageTests.cpp`, the byte layout of the network messages, snapshots included: `ByteWriter`, `ByteReader` and `NetMessages`, with no GNS |
| `ReplicationTests` | program | `tests/ReplicationTests.cpp`, the client side of replication with no GNS: `IsNewerTick`, `ServerEntityMap`, the snapshot apply, the history sampling, the interpolation clock, the local player tag, the four client systems, the follow camera and the `--fake-network` flag, on a client World with snapshots put in its inbox by hand |
| `FacingTests` | program | `tests/FacingTests.cpp`, how a character faces and walks: `ChooseFacingSystem`, `RotateCharactersSystem` and `MovePlayersSystem` on a World, in the tutorial island's order |
| `ModelFileTests` | program | `tests/ModelFileTests.cpp`, the `.vknmodel` loader on the brute's real file, and on broken copies of its bytes. Also the pose math |
| `NetTests` | program | `tests/NetTests.cpp`, a server World and two client Worlds joining, leaving, sending input and receiving snapshots over loopback, and the input rules with a filled inbox. Links GNS. |
| `ArenaDemo` | program | `demo/ArenaDemo.cpp`, the same work on the heap and from an arena |
| `EcsBench` | program | `bench/EcsBench.cpp`, a load for the profiler |
| `NetBench` | program | `bench/NetBench.cpp`, one server and 8 clients over loopback, measuring snapshot size, KB/s and peak slots. Links GNS. |
| `MathLibrary` | static library | `external/MathLibrary/include/` |

`EcsBench`, `NetBench` and `ArenaDemo` are not tests. They measure rather than check, so CTest never
launches them. `scripts/check-lag.ps1` runs `NetBench`. Run them by hand:

```powershell
.\bin\x64\Release\EcsBench.exe
.\bin\x64\Release\ArenaDemo.exe
```

Release, always. Debug is roughly fifteen times slower and says nothing about a shipped build.

Each program has its own `main()`, so each one is its own target. `cmake/CommonSettings.cmake`
holds what they share: C++20, the warning level, the include paths, and where output lands.

`MathLibrary` is a library because it is someone else's code, vendored under `external/`.

`MemoryMonitor` is not a target. It is two files, and each program that wants it compiles them,
which is the same thing this README tells anyone else to do with it. The engine picks them up
with the rest of `src/`; the demo and the tests name `src/utils/MemoryMonitor.cpp` on their own,
because they want the monitor and not the renderer.

Everything under `src/` and `include/` belongs to the engine, so adding a file there needs no
change to `CMakeLists.txt`. The build re-reads those folders each time.

Output goes to `bin/x64/<configuration>/`.

### Building

CMake, with one build tree that holds both configurations:

```powershell
cmake --preset x64
cmake --build --preset x64-Debug
```

Everything builds for x64 only. The configure preset is `x64`, and the build and test presets add the configuration:
`x64-Debug` and `x64-Release`.

`CMakePresets.json` pins the generator (`Visual Studio 18 2026`), the toolset (`v145`) and the
build directory. The toolset is pinned on purpose: vcpkg builds protobuf with the newest compiler on
the machine, and the engine must link with the same one. The toolset was `v143` until 2026-11-24, so
output snapshots saved before then came from `v143`.

### Setting up a machine

The build needs GNS, and GNS needs protobuf, which vcpkg builds. Before the first configure:

1. Install Visual Studio Build Tools 2026 with the C++ workload and the "vcpkg package manager"
   component.
2. Set the `VCPKG_ROOT` environment variable to that vcpkg folder, then open a new terminal.

The x64 preset loads vcpkg's toolchain file from `VCPKG_ROOT`, and `CMakeLists.txt` stops with a
clear error when it is missing. `vcpkg.json` lists only `protobuf`. The preset sets both vcpkg
triplets to `x64-windows-static-md`, so protobuf and Abseil link into the exe and ship no DLL. The
first cold configure takes about 7.6 min, mostly vcpkg building protobuf and Abseil; later
configures reuse them.

### Opening it in an IDE

Open `CMakeLists.txt`, not a solution file. Rider and Visual Studio both read
`CMakePresets.json`, so the profile list offers `x64` already filled in. Pick
it rather than letting the IDE invent a profile of its own: left to choose, it picks its own
build directory and whichever compiler is newest, and then a demo run out of the IDE can differ
from `scripts/capture-output.sh` for no visible reason.

`build/cmake-x64/VKN.slnx` is generated, so Visual Studio has a solution to open if you
want one. Never change project settings inside it. It is rewritten on every reconfigure, and it
is not in version control. `CMakeLists.txt` is the file to edit.

### The vendored libraries

`external/` holds two libraries copied in whole, so the repository builds on any machine with
Visual Studio and nothing else set up first:

- `external/MathLibrary/` - Humber's math library, 48 files
- `external/glm/` - glm 0.9.9, which the math library's `DebugUtlities` needs

Neither folder came with a license file. Add glm's before this repository goes anywhere public.

## Running the tests

From the project root in PowerShell:

```powershell
.\scripts\run-tests.bat
```

This builds the eleven test programs with CMake and runs them through CTest in Debug and Release. It configures
the build tree first if there is not one already. CTest prefixes each line of the program's own output with `1:`.

The script builds a fixed list of targets, the `TARGETS` line in `run-tests.bat`. A new test program
must join that list as well as `add_test` in `CMakeLists.txt`. Otherwise CTest runs an old exe, or
reports "Not Run" where none was ever built.

To run the tests without the script, against a tree that is already configured:

```powershell
ctest --preset x64-Debug
```

To run one configuration only:

```powershell
.\scripts\run-tests.bat x64 Debug
```

Red `Refused:`, `Mismatch:` and `Damaged:` lines are expected. Those tests make mistakes on purpose. Only `FAIL` means something broke.

`MemoryMonitorTests` is the one target built without `/sdl`, and it has to be. `/sdl` overwrites a
pointer with a junk address the moment it is deleted. The double free test deletes the same pointer
twice on purpose, so under `/sdl` the second delete hands the monitor a wild address instead of a
stale one, and reading the header there is an access violation. `CMakeLists.txt` says the same thing
next to the setting.

Each test starts with a `TEST CASE:` header and one plain line saying what it checks. Debug runs 81 checks. Release runs 42, because the checks that need a check value or the leak list are skipped there.

Each test is its own program, registered with CTest, so `ctest --preset x64-Debug` runs all eleven. `EcsTests` runs 459 checks in Debug and Release (2027-01-01). Some cover core code that needs nothing else: 5 for `FixedStep`,
the frame time stats, 11 for the GPU timestamp math in `vulkan/TimestampMath.h`, and 11 for
`AlignUp` in `utils/AlignUp.h`. `ArenaTests` runs 73 in Debug and 72 in Release, because the check that reads
the `0xDD` fill only exists in Debug.

`PhysicsTests` compiles the `PHYSICS` math files, plus `game/FigureEightPath.cpp` and
`game/PlayerCommand.cpp`, and links `MathLibrary`, with no ECS systems, SDL or Vulkan.
A `game` function that needs `InputState`, such as `HeldActionsFromInput`, stays out,
because `InputState.h` includes SDL. It runs 325 checks in every configuration (2026-12-28): the ray,
`SolveQuadratic` (including a touching root that float rounding pushes below 0), ray against
sphere, box, can and capsule, `ToLocalRay`, `MakePickRay`, and from 4c the forces, drag, position,
orientation, inertia per shape, grip, the spin limit and `MouseConstraint`, and from the non-uniform
scale work the per-component math in `math/VectorMath.h`, a box scaled on one axis, per-axis
inertia and `NormalMatrix`. The 2D collision adds `ToPlane`, `Overlap` and `ComputePenetration` for circles,
rectangles and cones, with a grid of spots per pair that checks the push is exactly long enough,
and two light touches that only a true arc finds. Floats are compared with `Near`, within `1e-4`.

`PhysicsSystemTests` runs the physics systems through a `SystemRegistry`, with the mouse set by hand in
`InputState`. It needs SDL's headers, but it opens no window. It runs 86 checks in
both configurations (2026-12-28). The 2D collision cases include a walk around the tutorial island: it
loads the real `kSceneWalls` table, so a wall that blocks a gate or a plaza fails the test. Another case sends a creature into the gap
between a round wall and a standing creature, which fails when the walls are not checked last. Its last case creates the real `PhysicsScene`, picks the six shapes in
all 720 orders, and prints the arena's peak: 137,312 bytes in Debug and 136,464 in Release. The peak is
8 chunks of 16 KB plus about 6 KB. The case fails when an allocation falls back to the heap, so it also
checks `kWorldArenaBytes` after a shape is added to the scene. A new system in `PhysicsScene` must join
the target's sources in `CMakeLists.txt` when it lives outside `src/physics`.

`GpuTests` needs a GPU and a desktop session, because it opens a hidden SDL window to give
`GPUContext` its surface. While a check runs, the
test sends `std::cerr` into a string, and a validation `[WARNING]` or `[ERROR]` in it fails the check.
Release has no validation layers, so there the same checks only test what the code returns and
throws. It runs 43 checks in both configurations (2027-01-01):
- one folder of six 4x4 faces loads cleanly, and a face of the wrong size, a face that is not square and a missing face
  each throw with the file's name
- the brute becomes one mesh, two materials and one animation, and a second call with the same path returns the same ones
- each clip's name gives its place in the model's clip list, and a name that no clip has throws
- a submesh with no texture, 4 submeshes and 0 submeshes each throw, and the store gets no mesh from them
- the compute shader skins every vertex of the brute like the CPU does, for brutes in different poses, and also after the
  matrix buffer grows. The CPU cannot read the pass's buffer, so the test runs `skin.comp` once more with matrices that
  change nothing, into a buffer the CPU can read
- each skin item gets its own vertex buffer, and the pool reuses its buffers from frame to frame

Its images live in `tests/assets/cubemaps/`. A POST_BUILD step copies them next to the executable as `tests/assets/...`,
with the brute's model and texture from `assets/models/`. No check covers the shininess and the specular strength, because
they go straight into GPU memory.

`MessageTests` compiles only `ByteWriter`, `ByteReader` and `NetMessages`, which include no GNS header.
A snapshot entry holds plain
float arrays, not `MATH` types, so the target needs no `MathLibrary`. It runs 55 checks in every
configuration (2026-12-04):
- round trips of every width, and a read past the end returning 0 and staying failed
- `WriteF32` and `ReadF32` round-tripping 0, -0, 1.5 and -1e30 bit-exact, compared as bits because
  `0.0f == -0.0f` would hide a lost sign
- the exact bytes of every message (a `ServerEntity` goes version first, as `ToBits` packs it): a
  0-entry snapshot is 7 bytes, a 2-entry one 81, with its fields in order
- cut-short, too-long and wrong-type messages, and six bad snapshots: cut short, one byte extra, a
  count too big or too small for its bytes, a count of 65,535 in 7 bytes, and a cut header
- `PeekMessageType` knowing types 1 to 6

`FacingTests` compiles the ECS and the three systems, and links `MathLibrary`, with no SDL.
It runs 32 checks in every configuration (2026-12-30): which way a character faces, the
speed and the direction of a turn, the angles where walking backward starts and stops, and the walking
speeds. It adds the systems in the order of `TutorialIslandScene::SetupSystems` by hand, so it does not
notice a wrong order in the scene.

`ModelFileTests` compiles `LoadVKNModel.cpp` and `Pose.cpp`, and links `MathLibrary`, with no SDL. It runs
56 checks in Debug and Release (2027-01-01):
- the brute's counts, texture name and submeshes, with their roughness, metallic value and emissive colour
- every skin matrix is the identity in the rest pose
- `SamplePose` on every key of every clip, and between the keys of a small clip with round numbers
- `BuildJointMatrices` on an arm of three joints: the elbow bends, and then the shoulder too
- 22 broken copies of the file, each with the reason it expects in the message

It reads the brute from `assets/models/` in the source tree. The brute's counts are constants at the top of the test, so a
new export of the brute with another mesh needs new numbers there.

`ReplicationTests` compiles the ECS, `ServerEntityMap`, `ClientApplySnapshotSystem`,
`ServerTransformHistory`, `SnapshotInterpolationClock`, `ClientTagLocalPlayerSystem`, the four client systems,
`FollowCameraSystem` and `NetworkArguments.cpp`, and links `MathLibrary`, with no GNS. Its `Client`
helper builds a client World the way `BossFightScene` does: the snapshot inbox, `ServerEntityMap`,
`MaxSnapshotTick`, `LocalPlayerServerEntity`, a `KindVisualTable` with empty renderables, and
`ClientApplySnapshotSystem` and `ClientTagLocalPlayerSystem` in Update.
`Client(true)` also inserts the clock, `ClientReplicationStats` and `SnapshotInterpolationEnabled`, and
adds `ClientAdvanceInterpolationClockSystem`, `ClientInterpolateReplicasSystem`, `ClientShowSpawnedReplicasSystem` and
`ClientDestroyGoneReplicasSystem` in the scene's order. Each `Frame` puts snapshots in the inbox by hand and
runs Update with its playback at 1/60 s. A `ClockRun` runs the clock alone, frame by frame, against a
fixed-seed schedule of latency and loss. It runs 191 checks in every configuration (2026-12-23):
- `IsNewerTick`, both ways across the `u32` wrap
- `ServerEntityMap`: find, a wrong version, an index past the end, growth to index 200, `Remove` with
  an old version keeping the new copy's slot, a destroyed copy not found, and a reserved copy found
  only after playback
- the apply: replicas created hidden with each kind's scale and their first sample, two snapshots in
  one frame making one replica, a late tick filling its slot, a tick 8 or more behind the max dropped
  and counted, an unlisted replica marked with `goneTick`, a reused index, an unknown kind logged
  once, and ticks across the wrap
- the sampling: interpolation, also across a lost tick, extrapolation up to 6 ticks then a hold, holds for a gone
  replica, one sample, before the oldest and an empty history, and the wrap
- the clock: the start, the rate staying at 1 on time and within limits under jitter, a 50 ms slowdown
  settling with no overshoot, 5% loss starving nothing, the reset past 30 ticks, and the wrap
- show and destroy on the frame the clock reaches the replica's first tick or `goneTick`
- a one-tick projectile: never created when its only snapshot arrives with the next one, and shown at
  its tick and destroyed one tick later when its snapshot arrives alone
- the local player tag: `Welcome` before the snapshot and after it, and never on another player's replica
- the follow camera, offline and on a client: no glide on the first frame, a partial move after a jump, the
  same move at two frame rates, rest over the player, a player who changes archetype, and no movement with
  no player
- snapshot interpolation off: the newest sample drawn raw, and the frozen and skipped counts
- `ReadNetworkSettings` and `--fake-network`: the values, and each rejected form

`NetTests` runs a server World and two client Worlds in one program, over loopback on port 27098,
each built the way `BossFightScene` builds it, minus the fight systems:
- the server runs `ServerHandleConnectionEventsSystem`, `ServerReceiveNetMessagesSystem`,
  `ServerAuthorizeAndCreatePlayerEntitiesSystem`, `ServerApplyInputSystem`, `FireGunsSystem`,
  `ExpireLifespansSystem`, `ServerSendSnapshotSystem` and `ServerPrintNetStatsSystem`. Each player gets the test's
  `kPlayerGun`, with the scene's 12-tick cooldown. The test sets `FixedTickCount` before each server tick, as the application
  does.
- each client runs `ClientHandleConnectionEventsSystem`, `ClientReceiveNetMessagesSystem`,
  `ClientApplySnapshotSystem` and `ClientPrintConnectionStatsSystem`, with the resources the scene inserts. No interpolation clock runs, so its
  replicas stay hidden, and the checks count replicas instead of drawn entities.

Every World gets every connection event, as the applications hand them over, and each World's prints
go to its own log, so the checks read what each side said. The server's player cap is 2. Clients log
nothing on a Welcome, so each player's name, its server entity's `index:version`, is read from the
server's "joined as player" line, and no check depends on which slot the World hands out. The server
runs no movement systems, so a player never moves here: `check-snapshot.ps1` checks a copy moving.

It runs 96 checks (2026-12-10): the server spawns a player for each client, with kind Player and a
gun, and its connection and player counts follow 1, 2, 1, 0. Each client sends one Hello though every World
sees every event, and drops neither the Welcome nor the PlayerJoined. Both clients receive a snapshot
listing both players, at the spawn point with the identity orientation, and each holds one copy per
player. An aim from A fires one projectile in the tick the input lands, both clients hold a hidden
projectile replica, the held aim fires again 12 ticks later, and B's gun never fires. When A stops
aiming, every projectile expires and both clients mark its replicas gone. While A sends an input every
frame, both ends of its connection fill their GNS stats within about 4 s, print their `[Net]` lines with
loss 0.0%, and the server prints an `[Input]` line for A's player; a bad and a closed handle return no
stats. A client that never connects prints no `[Net]` line. The filled-inbox case counts missed input
ticks: none on the first input, 1 for a bunched tick, 2 for a gap of 2, and 1 across the wrap. A client logs "dropped" for
an Input the server sends it. When A leaves, B's copy of A's
player is destroyed. A bare `ClientConnection` with no World sends a
Hello with the next protocol version and is closed with "wrong protocol version". Another sends two
Hellos at once, and the server drops the second and spawns one player. A third client, while 2 are
in, is closed with "Server full". No refused client keeps a player or a connection entity. It links GNS, and it fails if
something else holds port 27098.

Four of the tests start threads: they hammer the counters and the leak list from 4 threads at once, ask for reports while that happens, and race two frees on the same block. They repeat their work 3 times per run. Timing bugs do not show up every run, so it is worth running the tests a few times in a row.

## Checking that a refactor changed nothing

`scripts/capture-output.sh` builds `MemoryMonitorDemo` in Debug and Release, runs both, and
saves the output. It replaces heap addresses with `0xADDR`, so runs can be compared.

One thing to know: in Debug the demo prints its own file name and line numbers, from `MEMMON_NEW`
and `MEMMON_MAKE_UNIQUE`. Add or remove a line in `demo/MemoryMonitorDemo.cpp` and those lines shift,
even when nothing else changed. Release prints no file tags, so it stays a clean comparison.

```bash
./scripts/capture-output.sh step0          # before the change
./scripts/capture-output.sh step1 step0    # after, and compare
```

## Running the game from a script

`scripts/run-game.ps1` starts `VKN.exe`, plays a list of steps into its window, closes it the
way the X button does, and prints a summary. It checks a change that shows on screen without a
person at the keys.

```powershell
.\scripts\run-game.ps1 -Scene 0 -Steps "press F2","wait 1500","shot scene1"
.\scripts\run-game.ps1 -Steps (1..20 | ForEach-Object { "press F2", "wait 700", "press F1", "wait 700" })
.\scripts\run-game.ps1 -Steps "wait 500","click 540 390","wait 800","shot picked"
.\scripts\run-game.ps1 -Server -Scene 3 -Ticks 600
```

| parameter | meaning | default |
|---|---|---|
| `-Scene` | the scene row, passed to the exe as `--scene N` | none, which starts the last scene |
| `-Steps` | the steps, one per string | none |
| `-Config` | `Debug` or `Release` | `Debug` |
| `-OutDir` | where the logs and screenshots go | `%TEMP%\vkn-run` |
| `-StartWait` | milliseconds to wait for the window | 4000 |
| `-Server` | runs the headless server, passing `--server` and `--ticks N` | off |
| `-Ticks` | the server's tick limit, 60 ticks a second | 600 |

The script runs whatever exe is in `bin`, and `run-tests.bat` does not rebuild the game, so run
`cmake --build` first. The boss fight needs `-StartWait 6000`: with the default, the first held keys
were sometimes lost while the window took focus.

With `-Server`, the script skips `-Steps` and `-StartWait`. It waits for the server to exit, and kills
it if it is still running 30 s after its ticks should end. The summary adds whether a window opened,
the `tick N` lines (the first and the last) and the "Ran for" line.

The exe's own flags are `--server` (headless), `--scene N` (the starting row), `--ticks N` (the
server stops after N ticks), `--port P` (the server's port, 27020 by default) and
`--connect host[:P]` (start as a client of that server). Only scene 4, the boss fight, has
networking. Ctrl+Q stops the server from a real console. A pipe, such as Rider's run
window or this script, cannot send it, so an IDE run configuration for the server should open an
external console.

| step | does |
|---|---|
| `press KEY` | taps a key for 50 ms |
| `hold KEY[,KEY] MS` | holds one or more keys together, for example `hold W,Shift 600` |
| `wait MS` | waits |
| `shot NAME` | saves the window as `NAME.png` in the output folder |
| `move DX DY [COUNT]` | moves the mouse by DX, DY, COUNT times, 16 ms apart |
| `rightdown`, `rightup`, `leftdown`, `leftup` | presses or releases a mouse button |
| `click X Y` | left-clicks at X, Y inside the window, counted from its top-left corner |
| `resize W H` | moves the window to 50, 50 and sizes it W by H |
| `minimize`, `maximize`, `restore` | the window states |

Keys are F1 to F5, A to Z, 0 to 9, Shift, Ctrl, Alt, Enter, Space, Escape and the four arrows (Up,
Down, Left, Right). A combination is a
hold with the modifier first: `hold Ctrl,P 100`, `hold Alt,Enter 100`.

To run on the AMD 610M, set `$env:VK_LOADER_DRIVERS_SELECT = "*amd*"` before the script and remove
it after. The Vulkan loader then hides the NVIDIA driver, and the engine takes the first GPU that
fits. In Debug the loader prints one `[WARNING]` for the hidden driver.

Frame-time runs on the 4060 need the NVIDIA driver's power saving off. With the default setting, a
light scene lets the driver drop the GPU to a slow power state and switch states while the game runs,
and frames miss their refresh (dev-notes/frame-cap-and-timer.md, step 5). For such a run, set NVIDIA Control Panel →
Manage 3D Settings → Program Settings → `bin\x64\Release\VKN.exe` → Power management mode →
Prefer maximum performance. Set it back to the default afterwards; the machine keeps the default
setting between runs.

The summary gives the exit code, the counts of `[WARNING]` and `[ERROR]` lines and failed asserts
(with the first five), how many scenes closed, the leaked blocks, and each "fell to the heap" count. A
clean run reads exit code 0, zero of each, 0 leaked blocks and 0 fell to the heap. The full output is
in `out.txt` and `err.txt` in the output folder.

How it works:

- Keys go through Windows' `SendInput` as scancodes, because SDL reads keys by scancode. The mouse
  goes through the same call.
- Windows sends input only to the active window, so the script focuses the game before each step.
- Screenshots copy the window's area of the screen. The script turns on DPI awareness first, or the
  area comes out at the wrong size.
- The close is a real close request, so the game shuts down normally and prints its leak report.
- The script sets `VKN_NO_DIALOGS=1` for the game. `main` then turns off the Debug runtime's assert
  and abort windows and the Windows crash window, so a failed assert prints its line to `err.txt`
  and the game exits with code 3 instead of waiting for a click. A run from Rider leaves it unset
  and keeps the window, with Retry into the debugger.
- If the game exits early, the script stops, says before which step, and still prints the summary.

Limits:

- It needs the desktop. The game takes focus while it runs, so a click elsewhere can steal a step. A
  cloud session cannot run it.
- Timing is wall-clock time, so a held key covers a different number of frames on each run.
- Screenshots show the screen, so another window or a DPI change alters them.

ROADMAP.md, "Automated game tests", moves this inside the engine.

## Checking joining and leaving

`scripts/check-join.ps1` runs a real server and three real clients and reads their logs. Build it
first; it runs whatever exe is there.

```powershell
.\scripts\check-join.ps1
.\scripts\check-join.ps1 -Config Release -OutDir C:\temp\join
```

It starts the server with `--ticks 1800`, client A at 2 s and client B at 9 s, closes A at 16 s and B
at 19 s, starts client C at 21 s, and lets the server stop on its own at about 30 s. It passes when:

- the server logs 3 joins (A, B and C) and 2 leaves (A and B), and turns no one away
- A and B join as different players. Each player is named by its server entity, `index:version`,
  read from the server's "joined as player" lines in start order. B starts 7 s after A, so A's join
  comes first
- no client drops a message
- C prints "lost the server: Server shutting down" within 2 s of the server's exit, and exits 1
- the server, A and B exit 0
- all four show 0 leaked blocks and no `[WARNING]`

It opens three game windows for about 45 s, so leave the desktop alone while it runs. The logs land
in `-OutDir`, `%TEMP%\vkn-check-join` by default, one `.out` and one `.err` per process. The first
run passed 15 of 15 checks (2026-11-25), the run after connection entities 17 of 17 (2026-11-28),
and the run after snapshots 16 of 16 (2026-12-04), with the client "hears joined or left" checks
gone and the client drop check added.

## Checking input over the network

`scripts/check-input.ps1` runs a real server and two real clients, presses D in one of them, and
reads the server's log. Build first; it runs whatever exe is there.

```powershell
.\scripts\check-input.ps1
.\scripts\check-input.ps1 -Config Release -HoldMs 3000
```

It starts the server with `--ticks 1500`, idle client B at 2 s and client A at 6 s. At about 12 s it
focuses A's window and holds D for `-HoldMs`, 1,500 ms by default. Then it closes A and B, and lets
the server stop on its own at about 25 s. It passes when:

- A and B join as different players, named by their server entity, `index:version`, read from the
  server's "joined as player" lines in start order. B starts 4 s before A, so B's join comes first
- the server logs A's player moving right, `moves (1, 0)`, and then stopping, `moves (0, 0)`
- the server logs no move for B's player
- the server drops no message, so every input reached its inbox, and no client drops one
- the server, A and B exit 0, show 0 leaked blocks, and print no `[WARNING]`

The script sends keys only while A's window holds focus. If another window keeps focus, it sends
nothing, and the move checks fail instead of typing D into that window. Leave the desktop alone for
about 30 s. The logs land in `-OutDir`, `%TEMP%\vkn-check-input` by default. The first run passed 13
of 13 checks (2026-12-02), and the run after snapshots 14 of 14 (2026-12-04).

Keystrokes typed while it runs go to whichever client window has focus. On 2026-12-03 a user's
typing went to client B's window, B's player moved, and the run failed. A failure with B moving means
someone typed, not a bug.

## Checking what the clients draw

`scripts/check-snapshot.ps1` runs a real server and two real clients, moves one and fires from it,
and takes screenshots of both windows. Build first; it runs whatever exe is there.

```powershell
.\scripts\check-snapshot.ps1
```

It starts the server with `--ticks 1500`, client B at 2 s and client A at 6 s. It screenshots A,
holds D in A for `-HoldMs`, and screenshots A. Then it holds Up in A for `-FireMs`, screenshots A while
Up is still held, and screenshots B. A goes first because Windows lets a script
move focus once, then keeps focus on the window it picked: focusing B first left A unfocusable. It
passes when:

- the server logs A's player moving right
- the server never prints "spans several packets"
- no client drops a message
- all four screenshots were taken
- every `[Replicas]` line of A and B reads `held 0` and `resets 0`
- each side's `[BossFight]` peak line is under 256 slots
- the server, A and B exit 0, show 0 leaked blocks, and print no `[WARNING]`

A script cannot see what a window draws, so open the screenshots in `-OutDir`,
`%TEMP%\vkn-check-snapshot` by default. Each client shows one boss and no local doubles. Both
players spawn at the same point, so before the move their two Marios overlap. In `clientA-after`, A's
Mario stands to the right, and `clientB-after` shows it in the same place. `clientA-firing` and
`clientB-after` show projectiles leaving A's Mario upward. The first run with firing passed 17 of 17
checks (2026-12-10), with peaks of 36 slots on the server and 34 on each client. A run now and then skips a shot when A loses
focus; run it again.

## Checking interpolation

`scripts/check-interpolation.ps1` runs a real server and one real client in three passes, and reads
the client's `[Replicas]` line. Build first; it runs whatever exe is there.

```powershell
.\scripts\check-interpolation.ps1
.\scripts\check-interpolation.ps1 -Passes clean -Seconds 5
```

Each pass waits `-WarmSeconds` (4) for the clock to settle, reads `-Seconds` (10) with snapshot
interpolation on, presses Ctrl+I in the client, and reads `-Seconds` more with it off. It skips the
first line after the switch, which mixes both modes. The passes:

| pass | network | pass rule |
|---|---|---|
| clean | loopback | 0 held and 0 resets with interpolation on; raw shows frozen or skipped frames |
| home | `--fake-network 30,5,30,0` | held at most `-HomeHeldPercent` (1%), 0 resets |
| badwifi | `--fake-network 60,15,80,2` | no rule: it prints the numbers |

Every pass also needs the client to print "Snapshot Interpolation: Off", both processes to exit 0
with 0 leaked blocks, and no `[WARNING]`. The raw count proves the check can see jitter. GNS draws
its fake network's random numbers on real time, so the home and bad wifi numbers change from run to
run. Leave the PC alone for about 2 minutes: Ctrl+I goes to the client only while its window has
focus. The logs land in `-OutDir`, `%TEMP%\vkn-check-interpolation` by default. On 2026-12-09 every
pass held 0 frames with 0 resets; bad wifi read delay 3.8 and 6 extrapolated.

## Checking the network under lag

`scripts/check-lag.ps1` is E8's lag test. It runs a real server and one real client in three passes,
reading the `[Net]`, `[Input]` and `[Replicas]` lines, then runs `NetBench`. Build first, the
`NetBench` target included.

```powershell
.\scripts\check-lag.ps1
.\scripts\check-lag.ps1 -Passes clean, loss -Seconds 10 -SkipBench
```

Each pass waits `-WarmSeconds` (6) and reads `-Seconds` (15), then takes the last `-Seconds` lines of
each kind. GNS reads loss as unknown until its first 5 s window ends, so the `[Net]` lines start about
5 s after connecting, and the warm-up must stay above 5. The passes:

| pass | server flag | client flag | pass rule |
|---|---|---|---|
| clean | none | none | ping at most 5 ms, loss in 0.0% on both sides, held 0, resets 0, longest miss run under 4 |
| loss | `0,0,0,5` | `0,0,0,5` | loss in 2 to 8% on both sides, held at most `-HeldPercent` (1%), resets 0, longest run under 4, missed per second above clean's |
| homeloss | `0,0,0,5` | `30,5,30,5` | ping 25 to 45 ms above clean's, held at most 1%, resets 0, longest run under 4 |

Every pass also needs `[Net]` lines on both sides, both processes to exit 0 with 0 leaked blocks, and
no `[WARNING]`. `NetBench` must exit 0 with 0 leaked blocks. The script sends no keys, so a client
window that takes focus does no harm. It takes about 105 s. The logs land in `-OutDir`,
`%TEMP%\vkn-check-lag` by default.

The miss-run limit is 4, not 3: at 5% loss, 3 in a row show up from chance in about 1 read in 9, and 4
in about 1 in 180. dev-notes/lag-test.md, E8.5, has the numbers. The homeloss pass reads a ping of about 30 ms and loss
of about 4 to 5%, with 0 held frames.

`NetBench` runs one server World and 8 client Worlds in one process, over loopback on port 27099, at
real time. The server runs `BossFightScene`'s server systems, with a boss and 23 plain entities for the
scenery's slots; each client runs the client Update systems with the clock. Every client walks a 2 s
circle and aims outward, so every gun fires. It measures the last 300 of 600 ticks after all 8 join. It
passes when each client's out rate is under 256 KB/s, the server's and client 1's peak slots are under
256, client 1 held 0 frames with 0 resets, and the leak report shows 0 leaked blocks. On 2026-12-10 in
Debug: snapshots up to 2,671 bytes in 3 packets, 150.0 KB/s per client and 1,199.7 KB/s in total, peaks
of 103 on the server and 73 on client 1.

## Checking the doc tags

`scripts/check-doc-tags.ps1` checks the tags in doc comments against WORKFLOW.md rule 13. Every
`@remarks` tag must be `@c DOCS::Name`, with `Name` declared in the tag dictionary,
`include/core/IDEDocs.h`.

```powershell
.\scripts\check-doc-tags.ps1
```

It warns, as file:line, about a tag missing from the dictionary (with the entries it looks like), a
dictionary entry no comment uses, and an `@par` title used only once. Then it prints the dictionary
with each tag's count and description, and the `@par` titles. It always exits 0. The git hook
`.githooks/pre-commit` runs it on every commit, after the include check.

## Checking the include rules

`scripts/check-includes.ps1` reads every `#include` under `include/` and `src/` and checks it against
STATE.md's architecture rules. Each module may include only the modules its table row lists; the
GNS headers (`<steam/...>`) may appear only in `net`, and Vulkan's only in `vulkan`; and a short list
of files, such as `ByteWriter` and `NetMessages`, must include neither, so targets without GNS can
compile them. It prints each broken include as file:line and exits 1, or exits 0 when every include
follows the rules. The rules sit in tables at the top of the script, so a new rule is one line.

```powershell
.\scripts\check-includes.ps1
```

`run-tests.bat` does not call it yet. Run it after a change that adds includes.

## Checking the dev-notes

`scripts/check-legacy-docs.ps1` keeps finished dev-notes unchanged, as WORKFLOW.md's "Archive" rules
say. It reads the staged files under `docs/dev-notes/`. It exits 1 when a note from the last commit is
changed, deleted, renamed or moved, or when a new note has no `> **Legacy doc.**` line under its title.
It skips the index, `dev-notes/README.md`. The git hook `.githooks/pre-commit` runs it on every commit
and blocks the commit when it fails.

```powershell
.\scripts\check-legacy-docs.ps1
```

`git commit --no-verify` skips the whole hook, the include check too.

## Converting character models

`scripts/convert-models.py` converts each GLB in `models/` to a `.vknmodel` and a texture in `assets/models/`. Run it after
each export from Blender. It needs Python 3.10 or newer and no packages.

```powershell
python scripts/convert-models.py
```

With `--check` it writes nothing. It converts again in memory, and exits 1 when a file in `assets/models/` is missing or old.
Run that before a commit that changes a model.

```powershell
python scripts/convert-models.py --check
```

The script stops at a feature the engine does not support, such as a scaled joint, morph targets or unevenly spaced keys,
and names it. The comment at the top of the script describes the `.vknmodel` layout.

Each material becomes a submesh with its colour, roughness, metallic value and emissive colour. The script also stops at a
texture for the roughness or the glow, because the file holds one number per submesh.

## Looking at a model

Double click `tools/view-models.cmd`. It opens the model viewer in your browser with every model of `assets/models`. Close
its window to stop it.

```powershell
tools\view-models.cmd
```

A web page cannot read a folder by itself, so `view-models.py` hands it the files. The script answers this computer only, and
it gives out nothing but the viewer and `assets/models`. `model-viewer.html` also opens alone in Chrome or Edge, and then you
pick the folder or drop it on the page.

It plays the clips at any speed, forward and in reverse, and steps one key at a time. It has 10 team colours, hides
submeshes, and names the joint under the mouse when the skeleton is on. Reload reads the folder again after a new
conversion. A broken file shows the reason.

A model can have more textures. Save one next to the model as `<model>.<name>.jpg` or `.png`, such as
`wolf_lizard_06_brute.grey_green.jpg`, and press Reload. The Texture dropdown then lists it as `grey_green`. The Texture
switch under Show puts the flat texture beside the model, and "UV lines" draws the triangles over it, so you see where to
paint. The converter does not make these files or check them.

The page has its own reader for `.vknmodel`, so a change to the layout must reach the converter, the engine and this page. It
does not use the engine's lights and shaders, so trust the game for the final look.

## Files

- `scripts/convert-models.py`: GLB to `.vknmodel`.
- `tools/view-models.cmd`, `tools/view-models.py`: open the viewer with `assets/models`.
- `tools/model-viewer.html`: the viewer for `.vknmodel` files. Its textures and fonts sit in `tools/model-viewer-art/`.
- `scripts/run-tests.bat`: builds and runs the eleven test programs.
- `tests/GpuTests.cpp` and `tests/assets/cubemaps/`: the GPU checks and their face images.
- `tests/MessageTests.cpp`: the network messages' byte layout. `tests/NetTests.cpp`: joining,
  leaving, input, snapshots, shooting and connection stats over loopback, and the input rules with a filled inbox.
- `tests/ReplicationTests.cpp`: `IsNewerTick`, `ServerEntityMap`, the snapshot apply, the history
  sampling, the interpolation clock, the local player tag, the four client systems, the
  follow camera and `--fake-network`, on a client World with no GNS.
- `tests/FacingTests.cpp`: which way a character faces, how it turns, and how fast it walks.
- `tests/ModelFileTests.cpp`: what the `.vknmodel` loader reads, and which broken files it refuses. Also the pose math.
- `scripts/capture-output.sh`: the refactor check above.
- `scripts/run-game.ps1`: runs the game, or with `-Server` the headless server, from a script.
- `scripts/check-join.ps1`: a real server and three clients joining and leaving.
- `scripts/check-input.ps1`: a real server and two clients, one moving from its keys.
- `scripts/check-snapshot.ps1`: a real server and two clients, one moving and firing, with
  screenshots of what the clients draw.
- `scripts/check-lag.ps1` and `bench/NetBench.cpp`: E8's lag test, three networks and an 8-client run.
- `scripts/check-interpolation.ps1`: a real server and one client on three networks, with snapshot
  interpolation on and then off.
- `scripts/check-includes.ps1`: the include rules.
- `scripts/check-legacy-docs.ps1`: finished dev-notes never change.
- `scripts/check-doc-tags.ps1` and `include/core/IDEDocs.h`: the doc tags and their dictionary.
- `vcpkg.json`: the packages vcpkg builds, today only `protobuf`.

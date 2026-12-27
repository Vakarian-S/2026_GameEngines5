# GameEngines5

A custom C++20 game engine from scratch.

While built for educational purposes, my goal is to keep adding features to the engine to create my own videogame
## What is in it

- **Entity component system (ECS).** Every game object is an entity. Each entity holds plain data
  components. Systems update every entity that has the components they need. The game logic runs
  60 fixed steps per second.
- **Vulkan renderer.** The renderer uses the Vulkan API to draw OBJ models with textures, materials, Blinn-Phong
  lighting and ray casted shadows. It also draws skyboxes and debug lines. 
- **Physics.** Based on a school assignment we have rigid body mouse picking: Click a box, sphere, cylinder or capsule to pick it, drag it, and swing it.
- **Multiplayer.** The game uses Valve's GameNetworkingSockets. It runs as a server or as a client.
  The server runs the game. Each client sends its input and draws the world that the server sends
  back. The client smooths movement between server updates using snapshot interpolation.
- **Debug tools:**
    - `MemoryMonitor` tracks every allocation and free, and reports leaks.
    - `Profiler` times named blocks of code on the CPU, and `GPUQueries` times render passes on the GPU.
    - `Arena` hands out memory from one large block instead of making many small heap calls.

## Scenes

F1 to F6 switch scenes. With no `--scene` flag, the game starts in the Tutorial Island Scene.

| key | `--scene` | scene                 | what it shows                                                                     |
|-----|-----------|-----------------------|-----------------------------------------------------------------------------------|
| F1  | 0         | Scene0                | 1,000 moving cubes for the ECS benchmark                                          |
| F2  | 1         | Scene1                | a statue in a ruined temple. Keys 1 to 4 pick a light scheme and a sky            |
| F3  | 2         | Physics Scene         | pick six shapes with the mouse and swing them. R respawns them                    |
| F4  | 3         | Pacing Scene          | two rows of sliding Marios. One row moves per frame, and the other per fixed step |
| F5  | 4         | Boss Fight Scene      | WASD moves the player, and the arrow keys aim and shoot                           |
| F6  | 5         | Tutorial Island Scene | a jungle island with a lagoon, ruins and palms. It has no player yet              |

Keys in every scene:

| key                            | does                           |
|--------------------------------|--------------------------------|
| WASD, Q, E, Shift, right mouse | fly the camera                 |
| G                              | show or hide the grid and axes |
| C                              | show or hide collider wires    |
| M                              | show or hide meshes            |
| Ctrl+P                         | next present mode              |
| Ctrl+L                         | next frame cap                 |
| Ctrl+K                         | turn shadows on or off         |
| Alt+Enter                      | toggle borderless fullscreen   |

## Layout

Each module has one folder in `include/` and one in `src/`:

| module    | holds                                                                                                  |
|-----------|--------------------------------------------------------------------------------------------------------|
| `ecs`     | the World, queries, systems and the command buffer                                                     |
| `math`    | the engine's math functions. Slowly being beilt to replace an external math library provided by Humber |
| `core`    | transforms, input, time, assets, the camera and debug lines                                            |
| `physics` | picking, colliders and rigid bodies                                                                    |
| `net`     | sockets and network messages                                                                           |
| `game`    | game components and systems. The netcode sits in `game/systems/netcode/`                               |
| `scenes`  | the six scenes                                                                                         |
| `vulkan`  | the renderer                                                                                           |
| `app`     | the window, the main loop, and the server and client start-up                                          |

Build targets:

| target                                                                                             | what it is                                                      | folder                         | platforms  |
|----------------------------------------------------------------------------------------------------|-----------------------------------------------------------------|--------------------------------|------------|
| `GameEngines5`                                                                                     | the engine and the game                                         | `Main.cpp`, `src/`, `include/` | x64        |
| `MemoryMonitorTests`, `EcsTests`, `ArenaTests`, `PhysicsTests`, `MessageTests`, `ReplicationTests` | test programs                                                   | `tests/`                       | x64, Win32 |
| `GpuTests`, `NetTests`                                                                             | test programs                                                   | `tests/`                       | x64        |
| `MemoryMonitorDemo`, `ArenaDemo`                                                                   | demos                                                           | `demo/`                        | x64, Win32 |
| `EcsBench`                                                                                         | a benchmark load for the profiler                               | `bench/`                       | x64, Win32 |
| `NetBench`                                                                                         | measures bandwidth with one server and 8 clients on one machine | `bench/`                       | x64        |
| `MathLibrary`                                                                                      | Humber's math library and glm 0.9.9                             | `external/`                    | x64, Win32 |

Programs build to `bin/<platform>/<configuration>/`.

## Building

The project builds on Windows with Visual Studio and CMake.

The x64 build needs GNS, and GNS needs protobuf. vcpkg builds protobuf. Before the first x64
configure:

1. Install Visual Studio Build Tools 2026 with the C++ workload and the "vcpkg package manager".
2. Set the `VCPKG_ROOT` environment variable to that vcpkg folder, then open a new terminal.

The first x64 configure takes about 8 minutes, because vcpkg builds protobuf and Abseil. Later
configures reuse them. The Win32 preset needs no vcpkg.

From the project root:

```powershell
cmake --preset x64
cmake --build --preset x64-Debug
```

The presets are `x64` and `Win32`. The build presets add the configuration: `x64-Debug`,
`x64-Release`, `Win32-Debug` and `Win32-Release`. In Rider or Visual Studio, open
`CMakeLists.txt` and pick one of these presets. [docs/tools/build-and-test.md](docs/tools/build-and-test.md)
has the full setup.

## Running

To play offline in one window:

```powershell
.\bin\x64\Release\GameEngines5.exe --scene 4
```

To play over the network, start a server. The server opens no window:

```powershell
.\bin\x64\Release\GameEngines5.exe --server --scene 4
```

Then start a client in a second terminal:

```powershell
.\bin\x64\Release\GameEngines5.exe --connect 127.0.0.1 --scene 4
```

The flags:

| flag                                              | does                                       |
|---------------------------------------------------|--------------------------------------------|
| `--scene N`                                       | starts in scene N                          |
| `--server`                                        | runs a server with no window               |
| `--ticks N`                                       | stops the server after N fixed steps       |
| `--port N`                                        | sets the server port. The default is 27020 |
| `--connect host[:port]`                           | runs a client and joins that server        |
| `--fake-network lag,jitterAverage,jitterMax,loss` | adds fake lag, jitter and packet loss      |

Run benchmarks and demos in Release: `.\bin\x64\Release\EcsBench.exe`. Debug is much slower and
says nothing about a shipped build.

## Tests

```powershell
.\scripts\run-tests.bat
```

This builds the test programs and runs them in Debug and Release on x64 and Win32. To run one
platform and configuration, add both as arguments: `.\scripts\run-tests.bat x64 Debug`. Some tests
make mistakes on purpose and print red lines. Only `FAIL` means something broke.

Other scripts in `scripts/`:

| script                    | does                                                                                 |
|---------------------------|--------------------------------------------------------------------------------------|
| `run-game.ps1`            | runs the game, plays keys into its window, and prints the warnings, errors and leaks |
| `check-join.ps1`          | runs a server and three clients that join and leave                                  |
| `check-input.ps1`         | checks that a client's keys move its own player on the server                        |
| `check-snapshot.ps1`      | checks that both clients see the boss and both players                               |
| `check-interpolation.ps1` | counts held frames and resets with interpolation on, then off                        |
| `check-lag.ps1`           | tests a server and a client under fake lag and loss, then runs `NetBench`            |

The game scripts open windows that take focus. Do not type while they run.

## Docs

[docs/README.md](docs/README.md) says which doc to open. Start with
[docs/living/STATE.md](docs/living/STATE.md). It lists what the engine has and the architecture rules.

# State

**Last updated:** 2026-12-27.

What the engine has today, and the architecture rules that hold everywhere. Read this first.

## Contents

- [What exists](#what-exists)
- [Architecture rules](#architecture-rules)
- [How to build and test](#how-to-build-and-test)

## What exists

| part | what it does | where | details |
|---|---|---|---|
| ECS | Archetype storage in fixed-size chunks (16 KB by default) from the World's `ChunkPool`. Each chunk holds every column for a range of rows. Systems loop with `Query::ForEachChunk`, which hands them one `ChunkView` per chunk. `Query::Any` returns the first chunk that holds a match, or nothing, for one-of-a-kind entities such as the local player. `CreateEntity(values...)` puts a new entity straight in its final archetype, in the World and through the command buffer. `World::Clear` empties every archetype in one call and keeps the archetypes, so a respawn reuses their chunks. Dead entity slots form a free list inside the slot table, linked through each dead slot's `row`. A `DEBUG::DebugWatch` tag stops the debugger in every system that reaches the tagged entity, or in one named system. Queries with a cached match list and `Query::Count`, and a command buffer for structural changes, bound to one World. A create recorded in the buffer reserves its slot at once and returns the real handle, which playback fills. Per-frame counters (`WorldFrameStats`), chunk takes and returns included. Each World also owns a `Resources` store: one value per type, up to 64, each built in its own block from the World's arena. Systems read a value with `SystemContext::Get<T>()`. The engine refreshes the time, the input and the draw list and debug line targets there with `Set<T>`. Each scene inserts the `Camera` once. `Insert<T>(args...)` builds a value that cannot be copied, such as a socket. `World::Clear` leaves resources alone. Single threaded | `include/ecs` | ECS.md; dev-notes/ecs-chunks.md, create-with-components.md, clear-the-world.md, intrusive-free-list.md, entity-breakpoints.md, resources.md |
| Systems and phases | Each scene owns a `SystemRegistry` and adds its systems in `OnCreate`. Phases run in order: Fixed (a 1/60 s `FixedStep`, 0 or more times a frame), Update, Extract. The command buffer plays back after each phase. `SetEnabled` switches a system off | `include/ecs`, `include/core/time/FixedStep.h` | ECS.md, dev-notes/systems-and-phases.md |
| Components and systems | Split by module, each with a `Components.h` and a `systems/` folder. A feature with its own components gets its own `XComponents.h` next to `Components.h`, such as `game/ReplicationComponents.h`, so a change there rebuilds only the files that include it. At about 4 component headers in one module, move every module's headers into a `components/` folder in one commit. The modules: `core` (transform, drawing), `physics` (motion, colliders, picking), `game` (Scene0's test load, and the Pacing Scene's row tags, `SlideRightSystem` and `SimulateLoadSystem`). `game/systems/netcode/` splits the netcode systems into `client/` and `server/`. WORKFLOW.md rule 9 has the system naming rule | `include/core`, `include/physics`, `include/game` | the headers |
| Transform | One component: position, a scale per axis (default `(1, 1, 1)`), a quaternion orientation. `ModelMatrix` is the one place translate × rotate × scale is built, and `NormalMatrix` builds the cofactor matrix that keeps normals right under uneven scale | `include/core/Components.h` | dev-notes/transform.md, dev-notes/non-uniform-scale.md |
| Input | `InputState`: keys held and pressed, mouse buttons held and pressed, the mouse position and the window size. `Application` sets it once a frame, and systems read it with `context.Get<InputState>()` | `include/core/InputState.h` | dev-notes/physics-scene.md |
| Renderer | Vulkan. Pipelines from `PipelineSettings`: lit meshes (Phong, up to 64 lights, a material per draw), the same with ray query shadows, the sky, and debug lines (one draw for all of them). The renderer draws the World's `Camera` resource. The scene hands over lights, a sky, a draw list and debug lines, and never sees a Vulkan type. The present mode is a setting (`include/core/PresentMode.h`): FIFO by default, or FIFO_RELAXED, MAILBOX or IMMEDIATE when the GPU offers them, with FIFO as the fallback. A mode change or a window resize rebuilds the swapchain at the start of the next frame | `include/vulkan`, `include/core/PresentMode.h` | dev-notes/vulkan-renderer.md, dev-notes/present-mode-and-fullscreen.md |
| Ray query shadows | Hard shadows from one ray per light per lit pixel. `GPUContext` enables ray query only when the GPU has it, and loads the acceleration structure functions. Each `Mesh` holds a BLAS built at load; `TopLevelAccelerationStructures` holds one TLAS per frame slot, filled from the `DrawList` on the CPU and built in the frame's command buffer before rendering. Set 0, binding 2 points at it. `phong.frag` compiles twice, plain and with `RAY_QUERY`; Ctrl+K picks the pipeline. A GPU without ray query draws without shadows | `include/vulkan/AccelerationStructure.h`, `TopLevelAccelerationStructures.h`, `shaders/phong.frag` | dev-notes/ray-query-shadows.md |
| Skybox | A `CubeMap` (one 6-layer image from a folder of six PNGs, `px` to `nz`) at set 0, binding 3. The sky pass draws one screen triangle at depth 1.0 between the mesh pass and the line pass, its direction from the inverse projection and the view's rotation, with z flipped for the cube map's left-handed convention. A scene picks its sky with `Scene::GetSky()`; the default empty handle means no sky, and the frame shows the clear colour | `include/vulkan/CubeMap.h`, `shaders/skybox.vert`, `shaders/skybox.frag`, `assets/skyboxes/` | dev-notes/skybox.md |
| GPU timers | `GPUQueries` writes timestamps around named zones (the mesh pass, the TLAS build) and averages them once a second for the stats line. Behind `GE5_PROFILING`; a GPU without timestamps shows no GPU time | `include/vulkan/GPUQueries.h` | tools/gpu-queries.md, dev-notes/gpu-timestamps.md |
| Debug lines | Lines, wire boxes, spheres, cylinders and capsules, plus the grid and axes in every scene (G toggles them) | `include/core/debug` | dev-notes/line-pipeline.md |
| Assets | `AssetStore` holds meshes, textures, materials and cube maps behind handles, cached by path or by value, freed only at exit. Scenes load through the `AssetLoader` interface | `include/core/AssetLoader.h`, `include/core/Handles.h`, `include/vulkan` | dev-notes/scene-switcher.md, dev-notes/skybox.md, dev-notes/resources.md (the rename) |
| Scenes | `Scene0`: 1,000 moving cubes, the benchmark for `Record`. `Scene1`: the lights and shadows scene, the statue Eirene in a ruined temple of Ionic columns, walls with windows, beams and rubble, with four light schemes on keys 1 to 4. Each scheme also picks a sky: sunset, night, red skies, and none for RGB windows. `PhysicsScene`: six shapes with collider wires to pick and dangle from the mouse. `PacingScene`: two rows of 10 Marios that slide and wrap, the top row moved per frame and the bottom per fixed step, with Ctrl+H cycling a fake CPU load. `BossFightScene`: a boss on a figure-eight and a player who moves on WASD and shoots on the arrow keys, in a walled arena; offline, R restarts the fight, and over the network the server runs the fight while each client draws replicas. F1 to F5 switch; C toggles wires, M meshes, and R in `PhysicsScene` clears the World and respawns the shapes | `include/scenes` | dev-notes/physics-scene.md, dev-notes/dangle-physics.md, dev-notes/live-fps-and-pacing-scene.md, dev-notes/boss-fight-scene.md |
| Camera | One `Camera` resource per World. A fly camera writes its view in every scene but the boss fight: WASD, Q and E, Shift, right mouse to look. It stores a position, yaw and pitch, so it never drifts. In the boss fight, `FollowCameraSystem` trails the entity with `LocalPlayerTag`: `MATH::ExponentialDecay` moves the look target toward it, the same at any frame rate, and `kDecayRate` (3) sets how tightly. On a client, `ClientTagLocalPlayerSystem` gives that tag to the replica whose server id came in `Welcome` | `include/core/Camera.h`, `include/core/FlyCameraController.h`, `include/game/systems/FollowCameraSystem.h` | dev-notes/fly-camera.md |
| App | `Application` owns the window, renderer, `SceneManager`, timer, frame cap, frame time stats and frame arena, and runs the loop. App keys: F1 to F5, G, Ctrl+I (snapshot interpolation on and off, on a client), Ctrl+P (next present mode), Ctrl+L (next frame cap), Ctrl+K (shadows on and off), Alt+Enter (borderless fullscreen). `--scene N` starts in scene N. `--connect host[:port]` makes the program a client, and `--fake-network lag,jitterAverage,jitterMax,loss` fakes what it receives. `--server` runs `ServerApplication` instead: no window and no renderer, only the Fixed phase at 60 ticks a second, `--port`, `--ticks N` to stop after N ticks, and Ctrl+Q in its console to stop | `include/app` | dev-notes/scene-switcher.md, dev-notes/headless-mode.md |
| Networking | The `net` module holds every GNS include. One `NET::NetworkLibrary` per program starts GNS and hands its connection events to the current World's `ConnectionEventQueue`. A server World holds a `ServerSocket` (listen socket and poll group), a client World a `ClientConnection`; each sends reliable or unreliable messages and reports `ConnectionStats` (ping, delivery, bytes in and out), which GNS updates in 5 s windows. Messages (`RequestConnection`, `Welcome`, `PlayerJoined`, `PlayerLeft`, `Input`, `Snapshot`) have a hand-written byte layout. The server keeps one connection entity per client and refuses a ninth player; inputs carry the client's tick, and the server applies the newest and counts the skipped ones. Each side prints a `[Net]` line once a second, and the server an `[Input]` line per player | `include/net`, `include/game/systems/netcode/` | dev-notes/join-and-leave.md, input-messages.md, lag-test.md |
| Replication | The server sends every `ReplicatedComponent` entity's transform and kind byte to every client in one unreliable snapshot each tick. A client keeps one replica per server entity, found through `ServerEntityMap` (an array indexed by server index, with a version check), with the last 8 ticks in a `ServerTransformHistoryComponent`. An interpolation clock draws replicas about 5 ticks (83 ms) in the past, blending between samples; a new replica stays hidden until the clock reaches its first tick, and a gone one lives until its `goneTick`. Local entities blend between fixed steps (render interpolation). The client simulates nothing and predicts nothing | `include/game`, `include/net/SnapshotInterpolationClock.h` | dev-notes/snapshots.md, snapshot-interpolation.md, networked-shooting.md |
| Frame timing | `Timer` counts nanoseconds with `SDL_GetTicksNS`. `FrameCap` holds a cap (off, 30, 60, 100, half the refresh rate, refresh minus 3) by sleeping with `SDL_DelayNS` to 1 ms before a fixed deadline, then spinning. `FrameTimeStats` sums the frame times once a second, and `Application` puts the line `FIFO \| cap off \| 239.8 fps \| 4.17 ms (min, max)`, plus the GPU times and, on a client, the ping, in the window title and the console. With no cap, FIFO and the display pace the loop | `include/core/time` | dev-notes/frame-cap-and-timer.md, dev-notes/live-fps-and-pacing-scene.md |
| Physics | Ray picking against four collider shapes, and rigid bodies held by a mouse constraint with inertia per shape. Boxes scale per axis; spheres and capsules need uniform scale, and cylinders x equal to z. Plain free functions in `PHYSICS`, called by the systems | `include/physics` | dev-notes/dangle-physics.md; picking in dev-notes/physics-scene.md |
| Tools | `MemoryMonitor`, `Profiler`, `Arena` | `include/utils` | tools/ |
| Tests | `MemoryMonitorTests`, `EcsTests` (with `FixedStep`, `FrameTimeStats`, the timestamp math, `AlignUp` and `Resources`), `ArenaTests`, `PhysicsTests` (with the per-axis scale math, `NormalMatrix`, `Lerp`, `Slerp`, `ExponentialDecay` and `BlendTransforms`), `MessageTests` (the byte layout of the network messages), in x64 and Win32, Debug and Release. `PhysicsSystemTests` (picking, the dangle systems and their debug drawing, and the arena peak of the real `PhysicsScene`), x64 only. `GpuTests` (`CubeMap` on a real GPU, with validation messages as failures) and `NetTests` (a server World and two client Worlds joining, leaving, sending input, receiving snapshots, shooting and reporting stats over loopback, with a player cap of 2), x64 only. `ReplicationTests` (the snapshot apply, the history, the clock, the client systems, the follow camera and the network arguments, with no GNS), in all four configurations. `NetBench` measures one server and 8 clients. `scripts/check-join.ps1` runs a real server and three clients, `scripts/check-input.ps1` and `check-snapshot.ps1` a real server and two clients, `check-interpolation.ps1` and `check-lag.ps1` a server and one client on fake networks | `tests/`, `scripts/` | tools/build-and-test.md |

## Architecture rules

1. **Layers.** Engine code never names a render backend's types. A backend may use core types. Only
   `app` sees every layer, and only `main` includes `app`. This keeps a second backend possible.
2. **Modules depend downward only.** `physics` may include `core`, `game` may include both, and `core`
   never includes `physics` or `game`. `math` sits below `core`: `core`, `physics`, `game`, `scenes`
   and `app` may include it, and it includes only MathLibrary's headers. `net` holds the only GNS includes; `game`, `scenes` and `app`
   may include `net`, and `core`, `physics` and `ecs` never do. `net`'s `ByteWriter`, `ByteReader`,
   `NetMessages`, `ServerEntity.h`, `NetMessageInbox.h` and `ConnectionStats.h` include no GNS header, so targets without GNS can use them.
3. **The ECS depends on the standard library only.** Its headers name no outside type. Per-World data
   such as input, the camera and the draw lists lives in `Resources`, which only the outer code names,
   so the ECS-only targets build without SDL, on Win32 too.
4. **Components are plain, trivially copyable data,** because a migration is a `memcpy`. The math types
   default their copies, so a component may hold them; a hand-written copy breaks `Register<T>()` at
   compile time.
5. **A new archetype row is zero bytes,** and no constructor runs. Every add or create of a component
   with data hands over its bytes; `T{}` is the default. ECS.md, "Rules of this engine".
6. **Structural changes go through the command buffer.** They apply at the end of the phase, so later
   phases see them and the same phase never does.
7. **A system gets everything through `SystemContext`,** never from the scene. A per-World value comes
   from `context.Get<T>()`.
8. **Input enters in one place.** `Application` fills `InputState` once per frame. Read presses in
   Update, not Fixed; held state is safe in any phase.
9. **Math is free functions on plain values.** Systems loop, call and write the result, so the tests run
   the math with no ECS.
10. **Scale is per axis, except on round colliders.** `TransformComponent.scale` is a `Vec3`. Normals use
    `NormalMatrix`, the cofactor of the model's 3x3, and picking, contacts and the box inertia tensor
    scale each axis on its own. A sphere or capsule needs all three components equal, and a cylinder
    needs x equal to z: scaled otherwise, each becomes a shape its inertia formula does not describe, and
    a debug build asserts.
11. **The ECS house rules** from Unreal Mass: ECS.md, appendix.
12. **Resources live per World, never in a static.** A listen server runs two Worlds in one process.
    Use `Set` for a value the engine refreshes, and `Insert` for one that is created once. A system
    reads one with `Get<T>()`, which asserts when it is missing. The World owns the camera: a scene
    inserts `Camera` in `OnCreate`, the scene or a system writes its view, and `Application` only
    reads it. One exception: GNS allows one
    instance per program, so `NET::NetworkLibrary` lives in the application, one per program, and
    `NetworkLibrary.cpp` reaches its event list through one documented static pointer, because GNS's
    status callback takes no context. Every socket, connection entity and event queue still lives
    per World.

## How to build and test

- Build: `cmake --build --preset x64-Debug`
- Tests: `scripts\run-tests.bat`

tools/build-and-test.md has the layout, the IDE setup and the rest.

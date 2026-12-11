# Dev notes

One note per finished feature: what was decided, why, and what it measured. Nobody updates these.

| note | what it holds | finished |
|---|---|---|
| profiling.md | how the profiler was built, and what it measured | 2026-09-30 |
| memory-manager.md | why the arena was built, and what it measured | 2026-10-01 |
| vulkan-renderer.md | all 8 renderer milestones, every decision and measurement | 2026-10-20 |
| scene-switcher.md | the scene switcher, `ResourceLoader` and its cache, `SceneManager` and `Application` | 2026-10-21 |
| fly-camera.md | why the fly camera stores angles, not a dual quaternion: the drift test and the options weighed, plus the input and wiring of step 1b | 2026-10-22 |
| line-pipeline.md | the second pipeline for debug lines: `PipelineSettings`, `LineBuffers`, the line pass | 2026-10-23 |
| systems-and-phases.md | the system registry, the phases and the fixed step, and what they measured | 2026-10-26 |
| transform.md | one `Transform` with a quaternion, and why nine math types became trivially copyable | 2026-10-27 |
| physics-scene.md | the physics scene: colliders, their wires, the C and M toggles, and picking | 2026-10-30 |
| dangle-physics.md | a picked shape hanging from the mouse: the handout and slides versions, inertia, grip, and what each milestone found | 2026-11-03 |
| ecs-chunks.md | archetype rows in fixed-size chunks from a `ChunkPool`, `ForEachChunk`, and the 4, 16 and 64 KB measurements | 2026-11-05 |
| create-with-components.md | `CreateEntity(values...)` and `CreateEntityByComponentIds`: a spawn with zero migrations, in the World and the command buffer | 2026-11-05 |
| clear-the-world.md | `World::Clear`, `Archetype::ReleaseChunks`, and R in `PhysicsScene` | 2026-11-05 |
| intrusive-free-list.md | the free slot list kept in each dead slot's `row`, `CheckFreeList`, and why `totalRows` left `WorldStats` | 2026-11-05 |
| entity-breakpoints.md | the `DEBUG::DebugWatch` tag, the system filter, and the `[[unlikely]]` that took back a 45% slowdown | 2026-11-05 |
| frame-cap-and-timer.md | `Timer` in nanoseconds, `FrameCap` with sleep then spin, the wait options measured, and the NVIDIA power-mode finding | 2026-11-11 |
| present-mode-and-fullscreen.md | `PresentMode` as a setting with a FIFO fallback, Ctrl+P switching through the rebuild path, Alt+Enter borderless fullscreen | 2026-11-11 |
| live-fps-and-pacing-scene.md | `FrameTimeStats` and the once-a-second title and console line, the `WorldFrameStats` rename, the Pacing Scene and its load steps | 2026-11-11 |
| gpu-timestamps.md | `GPUQueries`, `ScopedGPUTimer` and `PROFILE_GPU_SCOPE`: GPU time per zone, read after the fence, and why FIFO inflates it | 2026-11-12 |
| ray-query-shadows.md | ray query support on the device, mesh buffers for builds, one BLAS per mesh, a TLAS per frame slot, `shadowFactor` in two compiled shaders behind Ctrl+K, the floor, the ray offset, and the shadow cost | 2026-11-14 |
| non-uniform-scale.md | `Transform.scale` as a `Vec3`, the cofactor `NormalMatrix`, per-axis picking and box inertia, and why round colliders stay uniform | 2026-11-14 |
| skybox.md | the sky pipeline, `skybox.vert` and `skybox.frag` with one screen triangle, `CubeMap`, set 0 binding 3, the sky pass, the z flip, the face sheets, and `Scene::GetSky()` with one sky per Scene1 scheme | 2026-11-17 |
| resources.md | the asset rename, the `Resources` store on each World (`Insert`, `Set`, `Get`), `DeltaTime`, the draw list and debug line targets, and `SystemContext` trimmed to the World and the command buffer | 2026-11-19 |
| headless-mode.md | networking E1: one exe started with `--server`, `NullAssetLoader`, the Fixed-only server loop, `--ticks` and `--scene`, Ctrl+Q | 2026-11-20 |
| boss-fight-scene.md | networking E2: the Boss Fight Scene offline, `PlayerCommandComponent`, `FixedTickCount`, the figure-eight boss, shooting, hits and the restart | 2026-11-24 |
| join-and-leave.md | networking E3: GNS through FetchContent and vcpkg, the `net` module, one `NetworkLibrary` per program, connection events, joining and leaving | 2026-11-26 |
| input-messages.md | networking E4: connection entities, the command buffer's real handles, unreliable sends, the `InputNetMessage`, and lost inputs | 2026-12-02 |
| snapshots.md | networking E5: the snapshot layout, `ReplicatedComponent`, `ServerEntityMap` and its 1.6 to 1.8 times speedup over a map, and old snapshots | 2026-12-04 |
| snapshot-interpolation.md | networking E6: `Lerp`, `Slerp` and render interpolation between fixed steps, `ServerTransformHistoryComponent`, the interpolation clock, spawns and despawns in the delayed view | 2026-12-09 |
| networked-shooting.md | networking E7: the server's gun, projectiles on the replica path, the 256 slot cap, snapshot size with 8 shooters, and hits on the server | 2026-12-10 |
| lag-test.md | networking E8: `ConnectionStats` from GNS and its 5 s windows, the ping in the title, the `[Net]` and `[Input]` lines, fake loss on the server, `NetBench` and `check-lag.ps1` | 2026-12-10 |
| tools/ | the long original manuals of the Memory Monitor and the Profiler | 2026-10-20 |

## Plan steps

Other docs name the steps of a plan ("step 3", "4b"). These tables say where each one is written up.

**The networking plan, ended 2026-12-10.** It built the Boss Fight Scene: a headless server runs a small
boss fight, and up to 8 clients connect through Valve's GameNetworkingSockets. Joins and leaves go as
reliable messages, inputs and snapshots as unreliable ones, and clients draw the snapshots with
interpolation. The server decides everything, with no prediction. Its tasks are named "E5.8": task 8
of epic 5. Each note holds one epic's whole plan section.

| epic | feature | note |
|---|---|---|
| E1 | headless mode | headless-mode.md |
| E2 | the Boss Fight Scene offline | boss-fight-scene.md |
| E3 | join and leave over GNS | join-and-leave.md |
| E4 | input as unreliable messages | input-messages.md |
| E5 | snapshots as unreliable messages | snapshots.md |
| E6 | snapshot interpolation | snapshot-interpolation.md |
| E7 | shooting over the network | networked-shooting.md |
| E8 | the lag test | lag-test.md |

**The resources plan, ended 2026-11-19.** It came from ROADMAP.md, ECS, Hardening row 5. All three
steps are in one note, which holds each step's whole plan section.

| step | feature | note |
|---|---|---|
| 1 | rename the asset side | resources.md |
| 2 | the store | resources.md |
| 3 | move the context fields | resources.md |

**The skybox plan, ended 2026-11-17.** It came from ROADMAP.md, Rendering, "Skybox". All seven
steps are in one note, which holds each step's whole plan section.

| step | feature | note |
|---|---|---|
| 1 | a depth compare field, and no vertex binding without attributes | skybox.md |
| 2 | the sky shaders | skybox.md |
| 3 | `CubeMap` | skybox.md |
| 4 | set 0, binding 3, and the sky pipeline | skybox.md |
| 5 | the sky pass | skybox.md |
| 6 | the face images | skybox.md |
| 7 | who picks the sky | skybox.md |

**The ray query shadows plan, ended 2026-11-14.** No ROADMAP.md block covered it; it came from the
course assignment and the design talk of 2026-11-11. Each note holds its steps' whole plan sections.

| step | feature | note |
|---|---|---|
| 1 | GPU timestamps around the mesh pass | gpu-timestamps.md |
| 2 | ray query support on the device | ray-query-shadows.md |
| 3 | mesh buffers ready for acceleration structure builds | ray-query-shadows.md |
| 4 | `AccelerationStructure` and one BLAS per mesh | ray-query-shadows.md |
| 5 | a TLAS each frame, split into fill and build | ray-query-shadows.md |
| 6 | shadows in the shader | ray-query-shadows.md |
| 7 | fix artifacts and measure, with a floor | ray-query-shadows.md |
| 7, bonus | non-uniform scale | non-uniform-scale.md |

**The frame pacing plan, ended 2026-11-11.** It came from ROADMAP.md, Rendering, "Frame pacing and
the present mode". Each note holds its steps' whole plan sections.

| step | feature | note |
|---|---|---|
| 1 | `Timer` counts nanoseconds | frame-cap-and-timer.md |
| 2 | the present mode as a setting | present-mode-and-fullscreen.md |
| 3 | Ctrl+P switches the mode at runtime | present-mode-and-fullscreen.md |
| 4 | Alt+Enter fullscreen | present-mode-and-fullscreen.md |
| 5 | the frame cap with a precise sleep | frame-cap-and-timer.md |
| 6 | live fps in the title and the console | live-fps-and-pacing-scene.md |
| 7 | the pacing scene | live-fps-and-pacing-scene.md |

**The ECS hardening plan, ended 2026-11-05.** It came from ROADMAP.md, ECS, Hardening, rows 1, 2,
4, 7 and 12. Each step's note holds its whole plan section.

| step | feature | note |
|---|---|---|
| 1 | chunks | ecs-chunks.md |
| 2 | create with components | create-with-components.md |
| 3 | clear the World | clear-the-world.md |
| 4 | an intrusive free list | intrusive-free-list.md |
| 5 | entity breakpoints | entity-breakpoints.md |

**The plan that ended on 2026-11-03.**

| step | feature | note |
|---|---|---|
| 1 | the scene switcher and a smaller `main` | scene-switcher.md |
| 1b | the fly camera | fly-camera.md |
| 2 | the line pipeline | line-pipeline.md |
| 3 | systems and phases | systems-and-phases.md |
| 4.0 | one `Transform` with a quaternion | transform.md |
| 4a | the physics scene, colliders and their wires | physics-scene.md |
| 4b | picking | physics-scene.md |
| 4c | the dangle | dangle-physics.md |

# Headless mode

> **Legacy doc.** Written when this feature was finished, and never updated since. The code may have changed, so parts of it may no longer be accurate.

Epic E1 of the networking plan, which built the Boss Fight Scene over Valve's GameNetworkingSockets
and ended on 2026-12-10. Committed in 9569371 (2026-11-20). "E1.M" below means a task of that plan, and "E5"
or "E6.8" a part of another epic; README.md maps each epic to its note. The section below is the
epic's whole plan section.

**The epic:** A headless mode: the engine starts with a server flag, opens no window, and the Fixed phase still ticks.

**Done when:** A server run prints its tick count, opens no window, and closes clean.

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

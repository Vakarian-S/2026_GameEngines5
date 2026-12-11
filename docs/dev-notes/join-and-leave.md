# Join and leave over GNS

> **Legacy doc.** Written when this feature was finished, and never updated since. The code may have changed, so parts of it may no longer be accurate.

Epic E3 of the networking plan, which built the Boss Fight Scene over Valve's GameNetworkingSockets
and ended on 2026-12-10. Committed in 445d385 and 5efefb7 (2026-11-26). "E3.M" below means a task of that plan, and "E5"
or "E6.8" a part of another epic; README.md maps each epic to its note. The section below is the
epic's whole plan section.

**The epic:** Join and leave over GNS: the server hands the client an ID, and spawns or despawns its player.

**Done when:** Two clients join and leave, and the server's player count follows.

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

# The lag test

> **Legacy doc.** Written when this feature was finished, and never updated since. The code may have changed, so parts of it may no longer be accurate.

Epic E8 of the networking plan, which built the Boss Fight Scene over Valve's GameNetworkingSockets
and ended on 2026-12-10. Committed in 999351a (2026-12-10). "E8.M" below means a task of that plan, and "E5"
or "E6.8" a part of another epic; README.md maps each epic to its note. The section below is the
epic's whole plan section.

**The epic:** A lag test: a stats line (ping, loss, snapshot age, KB/s in and out) and GNS's fake loss at 5%.

**Done when:** Under 5% loss both ways, snapshot interpolation holds at most 1% of frames with 0 resets, no input miss run reaches 4, and `NetBench`'s 8 clients stay under 256 KB/s each with peaks under 256 entities.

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
  warnings, and `run-game.ps1 -Server -Scene 4 -Ticks 600` exits 0 with 0 leaked blocks. The lossy run with a
  real client came later, in E8.7's loss pass.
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

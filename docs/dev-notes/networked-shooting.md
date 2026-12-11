# Shooting over the network

> **Legacy doc.** Written when this feature was finished, and never updated since. The code may have changed, so parts of it may no longer be accurate.

Epic E7 of the networking plan, which built the Boss Fight Scene over Valve's GameNetworkingSockets
and ended on 2026-12-10. Committed in 92f59ad (2026-12-10). "E7.M" below means a task of that plan, and "E5"
or "E6.8" a part of another epic; README.md maps each epic to its note. The section below is the
epic's whole plan section.

**The epic:** Shooting: fire goes up as input, and the projectile comes back in a snapshot.

**Done when:** A client fires, and both clients see the projectile.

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

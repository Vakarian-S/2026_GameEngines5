# The Boss Fight Scene offline

> **Legacy doc.** Written when this feature was finished, and never updated since. The code may have changed, so parts of it may no longer be accurate.

Epic E2 of the networking plan, which built the Boss Fight Scene over Valve's GameNetworkingSockets
and ended on 2026-12-10. Committed in 613bcec (2026-11-21) and 8c5b138 (2026-11-24). "E2.M" below means a task of that plan, and "E5"
or "E6.8" a part of another epic; README.md maps each epic to its note. The section below is the
epic's whole plan section.

**The epic:** The Boss Fight Scene offline: a boss on a pattern, a player that moves and shoots, in one process.

**Done when:** The scene plays in one window, with no network.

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

# Snapshot interpolation

> **Legacy doc.** Written when this feature was finished, and never updated since. The code may have changed, so parts of it may no longer be accurate.

Epic E6 of the networking plan, which built the Boss Fight Scene over Valve's GameNetworkingSockets
and ended on 2026-12-10. Committed in 2942b10 (2026-12-09). "E6.M" below means a task of that plan, and "E5"
or "E6.8" a part of another epic; README.md maps each epic to its note. The section below is the
epic's whole plan section.

**The epic:** Interpolation from a `ServerTransformHistoryComponent` on each replica, drawn about 83 ms in the past, and local entities drawn between fixed steps.

**Done when:** The jitter from E5 is gone: on loopback, `check-interpolation.ps1` counts 0 held frames and 0 resets with snapshot interpolation on, and frozen or skipped frames with it off.

## E6. Interpolation

**The problem.** The client draws each replica where the newest snapshot put it. `ApplySnapshotSystem`
writes `TransformComponent` raw, once a frame, in Update. Snapshots arrive at uneven times, so a
frame gets zero, one or two of them, and a replica holds still for a frame, then jumps two ticks. E6
keeps the snapshots in a buffer, draws each replica a fixed time in the past, and blends between the two
snapshots on either side of that time. E6 also draws offline entities between the last two fixed
steps (E6.2), because both share one blend function.

| task | title |
|---|---|
| E6.1 | Our own `Lerp` and `Slerp`, and `BlendTransforms` |
| E6.2 | Drawing between fixed steps |
| E6.3 | `ServerTransformHistoryComponent` |
| E6.4 | The render time |
| E6.5 | A missing snapshot |
| E6.6 | Spawns and despawns in a delayed view |
| E6.7 | Splitting `ApplySnapshotSystem` |
| E6.8 | The checks |

**What the sources do, read 2026-12-04.**
- **Valve**, Source Multiplayer Networking (the Valve Developer Community wiki page, read from a
  saved copy because the site refused the fetch). About 20 snapshots a second, drawn 100 ms in the
  past (`cl_interp 0.1`), so one lost snapshot still leaves two to blend. The client clock is the last
  snapshot's server time plus the client's own frame time, and the render time is that clock minus the
  delay. The delay is `max(cl_interp, cl_interp_ratio / cl_updaterate)`. After two or more lost
  snapshots in a row, Source extrapolates in a straight line for at most 0.25 s
  (`cl_extrapolate_amount`).
- **Glenn Fiedler**, [Snapshot Interpolation](https://gafferongames.com/post/snapshot_interpolation/).
  The delay should survive two lost packets in a row, about 3 send intervals: about 85 ms at 60
  packets a second. He prefers Hermite for position, which needs velocity, and slerp for orientation.
  He advises against extrapolation for rigid bodies.
- **bevy_replicon 0.45.9** does no interpolation itself.
  [bevy_replicon_snap 0.2.6](https://github.com/Bendzae/bevy_replicon_snap/blob/main/src/interpolation.rs),
  built on replicon 0.29, keeps a `SnapshotBuffer<T>` component of the last 2 values per entity. It
  has no delay and no server clock: `t` is the time since the last snapshot arrived over one tick, and
  past one tick plus a frame the replica holds still. Timing by arrival keeps part of the arrival jitter.
- No source settles when a replica appears and vanishes in a delayed view, or how the client's clock
  catches up or slows down when it drifts.

### E6.1. Our own `Lerp` and `Slerp`, and `BlendTransforms`

**Settled, 2026-12-04.**
- `include/math/Interpolation.h` holds `MATH::Lerp(Vec3)` and `MATH::Slerp(Quaternion)`, free
  functions in the engine's naming. `VMath::lerp` and `QMath::slerp` are deleted in the same change.
  No engine code or test called them. `DQMath.h` and `Math2d.h` keep their own slerps for other types.
- `include/core/TransformBlend.h` holds `BlendTransforms(from, to, t)`: `Lerp` on the position and the
  scale, `Slerp` on the orientation. E6.2 and the snapshot blend both call it.
- Orientation is blended too, which changes only E6's side of E5.3's "positions only". The wire is
  unchanged. Nothing on the server turns yet, but the survival game's players and NPCs will.
- `Lerp` keeps `a + t * (b - a)`: exact at `t = 0` and when `a == b`, which covers E6's scale. It can
  miss `b` by one rounding step at `t = 1`, so tests compare there with a tolerance.
- `Slerp` changes from MathLibrary's:
  - Under `kSlerpLerpThreshold = 0.9999` (about 1.6° apart) it returns the normalized lerp. The old
    one skipped the normalize, and `MMath::toMatrix4` assumes a unit quaternion.
  - The angle comes from `atan2(sqrt(1 - d * d), d)`, not `acos`, which loses precision in float
    close to 1.
  - Rejected: GLM's threshold of `1 - epsilon`, because it sends nearly parallel quaternions into
    the imprecise sine divide.
- Rejected: nlerp everywhere. It is cheaper and looks the same at 17 ms gaps, but past `t = 1` it
  slows the turn, and E6.5 may extrapolate.
- `BlendTransforms` does not clamp `t`. Its callers do, because E6.5 may use `t > 1`.
- Rejected: Hermite, because it needs velocity on the wire, 12 bytes an entity more.
- `math` sits below `core`: `core`, `physics` and `game` may include it, and it includes only
  MathLibrary's headers. STATE.md rule 2 gets this line when the code lands. Header only, so no new
  CMake target. Moving the rest of the library is ROADMAP.md, Math row 1.
- Tests go in `PhysicsTests`, which already tests math and links MathLibrary on both platforms. A
  `MathTests` target waits for Math row 1. The checks: `t = 0` returns `a` exactly, `t = 1` lands on
  `b` within tolerance, `t = 0.5` on the midpoint, `b = -a` does not spin the long way, both `Slerp`
  branches return length 1, and `t = 2` keeps turning at the same rate.

### E6.2. Drawing between fixed steps

Moved from ROADMAP.md, Fixed step additions, 2026-12-04. Entities that move in Fixed change 60 times
a second, so at 240 Hz each position shows for 4 refreshes and the eye sees stutter (the Pacing
Scene's bottom row, dev-notes/live-fps-and-pacing-scene.md, step 7). `FixedStep` keeps its
accumulator private, so no system knows how far the frame is between two steps. The Darwin prototype
(branch `prototype/darwin`, 2026-11-28) drew each creature at lerp(previous, current, alpha).

**What the sources do.**
- **Bevy's `physics_in_fixed_timestep` example** keeps the truth in `PhysicalTranslation` and
  `PreviousPhysicalTranslation`. After the fixed loop it writes `Transform`, only the visual, at
  `previous.lerp(current, overstep_fraction)`.
- **[bevy_transform_interpolation](https://github.com/Jondolf/bevy_transform_interpolation)** keeps
  `Transform` as the gameplay value, writes the blend right after the fixed loop, and resets at the
  next step. An entity opts in with `TransformInterpolation`. A change made outside the fixed step
  resets the blend.
- **Godot** ([Using physics interpolation](https://docs.godotengine.org/en/stable/tutorials/physics/interpolation/using_physics_interpolation.html))
  blends for drawing only. A teleport calls `reset_physics_interpolation()`, which sets the stored
  previous transform to the current one, or the object "streaks".

**Settled, 2026-12-04.**
- `FixedStep::Alpha()` returns `accumulator / kFixedTimeStep`. `Application` sets a `FixedStepAlpha`
  resource after the Fixed loop and before Update. It is always below 1, because the loop stops when
  less than one step is left.
- `PreviousStepTransformComponent` holds the transform of the step before. Having it opts the entity in,
  so there is no separate tag.
- `StorePreviousStepTransformSystem` runs first in Fixed and copies the current transform into the
  previous one. Only roles that draw add it: the server has no Extract.
- `TransformComponent` stays the truth, as in Godot, and the blend lives only in the draw list.
  Rejected: Bevy's example shape, because splitting truth from visual renames the component in every
  movement system. Rejected: bevy_transform_interpolation's write-then-restore, because it needs a
  restore step and a check for changes made outside Fixed.
- `DrawRenderablesSystem` runs two queries: Transform + Renderable + PreviousStepTransform, blended with
  `BlendTransforms(previous, transform, alpha)`, and Transform + Renderable with `none`
  PreviousStepTransform, drawn raw. The reserve counts both. Rejected: one query with a `nullptr` check on
  `Column<PreviousStepTransformComponent>()`. It is as fast, but the two masks state the opt-in where a
  reader looks first.
- A spawn sets previous equal to the transform, because a new row is zero bytes (STATE.md rule 5) and
  would streak in from the origin.
- A teleport resets previous to the new transform, as Godot's reset does. The Pacing Scene's wrap
  needs it, or the entity slides across the box for one frame.
- Opted in: offline Mario, the boss and the projectiles in the Boss Fight Scene, the PhysicsScene
  shapes, and the Pacing Scene's bottom row. The client's snapshot replicas are not: E6's snapshot blend
  writes their transform, and the plain loop draws them.
- **Scene0 stays out.** Its 1,000 cubes are the `Record` benchmark, and opting them in would change
  its numbers against earlier commits. Its `WrapIntoBoxSystem` needs no reset.
- **Ctrl+I switches the blend off and on,** next to Ctrl+K in `Application`. Off publishes an alpha
  of 1, so the blend draws the current step and no system changes. It shows the stutter come and go
  in the Pacing Scene at 240 Hz, and gives E6.8 a before-and-after.
- The cost is up to one step of delay, 17 ms, which Bevy and Godot pay too.
- **Names, 2026-12-04:** `PreviousStepTransformComponent` holds this process's last Fixed step, and
  E6.3's `ServerTransformHistoryComponent` holds the server's ticks. An entity has one or the other:
  one this process moves in Fixed, or a replica the server moves. Rejected: names for the use, such as
  "local" and "online" interpolation (WORKFLOW.md rule 7). Rejected: merging both into one history,
  because every local entity would carry 8 slots (256 bytes) to use 1 (40 bytes), the merged system
  would still switch on two clocks, and gameplay reads a local entity's `TransformComponent` while a
  replica's truth is its history. A replica the client also simulates (ROADMAP.md, Networking row 1) is the
  first entity that could need both.

### E6.3. `ServerTransformHistoryComponent`

**Reopens E5.7 and E5.9, because E6 cannot work without it.** E5.7 applies only the newest snapshot
of a frame. A blend needs every tick, and two snapshots often arrive in one frame, so the older one
would leave a hole. In E6 every snapshot in the inbox is written, oldest first. E5.9's "old" becomes
"older than the history still holds", measured from the newest tick seen, and `droppedOld` counts
those for E8.

**Settled, 2026-12-04.**
- Each replica carries `ServerTransformHistoryComponent { ServerTransformSample samples[8]; }`, a ring.
  A sample is `{ u32 tick; Vec3 position; Quaternion orientation; }`, 32 bytes. Tick 0 means empty,
  so a zero-byte new row (STATE.md rule 5) is an empty history. This leans on server ticks starting
  at 1 (E5.9's limit).
- The slot is `(tick / kSnapshotIntervalTicks) % 8`, and a slot counts only when its stored tick
  equals the asked tick. A late snapshot fills its own hole, so arrival order stops mattering, and
  old samples need no removal. The divide keeps all 8 slots useful at a lower send rate (ROADMAP.md,
  Networking row 6).
- Per replica, not a ring of whole snapshots. Each replica blends from its own samples in a straight chunk
  loop, which house rule 7 prefers. A ring of messages is smaller (8 KB for 8 fight snapshots), but
  each replica would look itself up in two snapshots every frame. bevy_replicon_snap keeps its
  `SnapshotBuffer<T>` per entity too, and Valve keeps a history per variable (`CInterpolatedVar`, from
  memory). A profile showing the history writes in the top systems at 1,000 replicas would overturn
  this.
- 8 slots cover 133 ms at 60 Hz. The history must reach from one tick before the render time to the
  newest tick, so E6.4's delay must keep `slots × interval ≥ delay + 2 intervals`, checked by a
  `static_assert`.
- Size, an estimate from the layout: 256 bytes per replica, so a replica's row grows from about 72 to about
  330 bytes and a 16 KB chunk holds about 49 replicas. 1,000 replicas take about 330 KB.
- Only position and orientation: the kind fixes the scale (E5.3).
- **Trap:** with every snapshot applied, the second snapshot of a frame can list a server entity whose
  replica is only reserved. `ServerEntityMap::Find` returns nothing for a reserved handle, so the apply
  would create a duplicate. The apply collects a new replica's samples from all of the frame's
  snapshots and creates it once. E6.7 settles how.
- When a replica is shown and destroyed is E6.6's question.

### E6.4. The render time

From the prototype on branch `proto/e6-render-clock` (`findings.md`), and a scratch simulation of two controllers
over 8 fake networks and 4 frame rates.

**What the sources do.**
- **Valve:** the client clock is the last snapshot's server time plus the client's frame time, and the render
  time is that minus `cl_interp` (100 ms). The page does not say how the clock handles drift.
- **Gaffer:** a delay that survives two lost packets in a row, about 85 ms at 60 packets a second.
- **bevy_replicon_snap:** no clock. It blends over one tick after each arrival, so late arrivals show.
- **[Unity Netcode for Entities 1.4](https://docs.unity3d.com/Packages/com.unity.netcode@1.4/manual/time-synchronization.html)**
  steers the interpolation tick with a time scale, `InterpolationTimeScaleMin` 0.85 and `Max` 1.1 by default, and
  its manual says the tick never "goes back in time". The delay adapts to measured jitter
  (`InterpolationDelayJitterScale`, 1.25). The docs give no formula.

**Settled, 2026-12-04.**
- `RenderTick { u32 tick; float fraction; float averageError; bool started; }` is a client resource: a point on
  the server's tick timeline. A `u32` plus a fraction, not a float tick, which loses its fraction after 2^24
  ticks. Every difference goes through an `int32` cast, so it survives the wrap.
- Each frame it moves by `DeltaTime × 60 × rate`. The 60 comes from `FixedStep::kFixedTimeStep`.
- The error is measured only on a frame where a newer snapshot arrived, from that frame's newest tick:
  `error = newest − delay − render`. At that moment the ideal gap is exactly the delay.
- `averageError += 0.1 × (error − averageError)`, once per arrival. Snapshots come at a fixed 60 a second, so the
  average does not depend on the frame rate.
- `rate = clamp(1 + 0.05 × averageError, 0.85, 1.1)`, Unity's bounds. Time never runs backward.
- An error above 30 ticks (0.5 s) resets the clock to `newest − delay`: the first snapshot, a stall or a hitch.
- The delay is 5 ticks (83 ms), Gaffer's figure for 60 Hz. A `static_assert` keeps
  `slots × interval ≥ delay + 2 intervals` (E6.3).
- Rejected: three fixed speeds (0.95, 1.0, 1.05) from the gap each frame. The gap is a sawtooth between arrivals,
  so in the simulation it switched speed 37 times a second under 2 ticks of jitter, and after a 50 ms slowdown
  it parked at the edge of its band and never refilled.
- Rejected: a snap to each snapshot, Valve's description, because uneven arrivals would move the render time
  unevenly. Rejected: `SmoothNudge` on the clock (ROADMAP.md, Math, Smooth following), because it can step time
  back and pull every replica backward for a frame.
- Rejected: weight 0.05 with gain 0.1 or 0.2. It looks fine on paper, but in the sweep the gap overshot and took
  1.3 to 1.8 s to settle. E6.8's test checks for overshoot.
- `LastSnapshotTick.lastAppliedTick` becomes the newest tick received, renamed with E6.7.
- The blend's `t` is `(render − from) / (to − from)`, from the two history samples around the render time.

**Measured.** The simulation (`python sim/render_clock_sweep.py` on the prototype branch) at 144 fps:
weight 0.1 and gain 0.05 vary the speed by 0.7% under 2 ticks of jitter, recover a 50 ms slowdown in 0.7 s, and
starve no frame at 5% loss. A 120 ms slowdown, bigger than the delay, starves 58 frames at a 5-tick delay. The
live run under GNS's fake network (60 ms, jitter average 15 and cap 80, 2% loss):
- the rate stayed between 0.97 and 1.03;
- the gap averaged about 3.5 ticks, below the target, because the stats read it after the frame's step and the
  jitter clumps arrivals;
- 1 to 3 frames a second starved, at 60 and 165 fps;
- Vakarian saw smooth motion and no visible jumps.

The starving comes from a jitter cap equal to the delay. A delay that adapts to measured jitter is ROADMAP.md,
Networking row 11.

### E6.5. A missing snapshot

**What the sources do.**
- **Valve** extrapolates in a straight line from the history when snapshots run out, for at most 0.25 s
  (`cl_extrapolate_amount`), because the errors grow too big after that.
- **Unity Netcode for Entities** extrapolates for at most `MaxExtrapolationTimeSimTicks`, 20 ticks by default.
- **Gaffer** says extrapolation fails for rigid bodies, and works for straight motion over about 50 to 250 ms.
- **bevy_replicon_snap** holds.

**Settled, 2026-12-04.**
- When no sample lies ahead of the render time, the replica keeps blending its newest sample and the one before it
  with `t` above 1: a straight-line guess at the same speed and turn rate. `BlendTransforms` does it, since it
  does not clamp `t` (E6.1).
- The guess stops at `kMaxExtrapolationTicks = 6` (100 ms), and the replica then holds at the guessed position.
  Rejected: holding at the last real sample, which adds a backward jump.
- Rejected: holding from the start. The prototype's starving lasted about a frame each time, and a hold costs a
  stop, then a leap of the distance the server's entity moved, 0.1 units a tick at Mario's 6 units a second.
- The cap is shorter than Valve's and Unity's, because Mario stops and turns at once on input. A guess that keeps
  walking after he stopped is off by at most 0.6 units, about half his body, against 1.5 at 250 ms. Measured
  corrections that stay small at 100 ms would allow a longer cap.
- A replica with one sample, such as a new one, has no speed to guess from, and holds.
- When the real snapshot arrives, the replica jumps by the guess's error. E6 does not smooth it. Smoothing it is
  ROADMAP.md, Math, Smooth following, built if the jumps show.
- Only the newest edge is guessed. A lost snapshot with samples on both sides is already spanned by the blend.
- The guess changes only what the client draws. The server never sees it, and lag compensation (ROADMAP.md,
  Networking row 10) rewinds to the render time, not to the guess. Client code that reads a replica's transform
  sees the guess, which matters once prediction (Networking row 1) collides with replicas.
- Only position and orientation are guessed. Discrete state, such as health or a door, applies when it arrives.
- **Trap for later:** a server teleport looks like a huge speed between two samples, so a guess would fly off.
  Nothing teleports today. The first teleport needs a "do not guess across this" flag in the snapshot.
- E8's stats line can count guessed frames and held frames apart. A held frame means the cap ran out.

### E6.6. Spawns and despawns in a delayed view

**Corrects a first draft of E6.3.** With E5's full-state snapshots, a snapshot that arrives without an entity proves
the entity is gone at that tick. A lost snapshot never arrives at all, so it cannot be mistaken for a despawn.
The doubt returns with delta snapshots (ROADMAP.md, Networking row 4), which split the state across messages.

**What the sources do.** Unity Netcode for Entities 1.4
([Spawning ghost entities](https://docs.unity3d.com/Packages/com.unity.netcode@1.4/manual/ghost-spawning.html)):
interpolated ghosts "spawn when the NetworkTime.InterpolationTick is greater or equal to" their spawn tick. Until
then the data waits in a `GhostSpawnQueue`, not in an entity. Predicted spawns are created at once and matched to
the server's later. Neither Unity's spawning page nor Valve's page says when an interpolated entity despawns.

**Settled, 2026-12-04.**
- A new replica is still created when its first snapshot arrives, so later snapshots fill its history through the
  same `ServerEntityMap` lookup. It has no `RenderableComponent` yet, and carries
  `PendingSpawnComponent { u32 firstTick; ReplicatedKind kind; }`. `DrawRenderablesSystem` skips it for free.
- `ShowSpawnedReplicasSystem` runs in Update after the blend. When the render time reaches `firstTick`, it adds the
  kind's renderable from `KindVisualTable` and removes `PendingSpawnComponent`: two structural changes per spawn.
- Rejected: Unity's queue. It avoids an entity for things never shown, which saves nothing at this scale, and it
  needs a second place to collect samples for replicas not spawned yet. A profile where hidden replicas cost real
  time, thousands of spawns a second, would overturn this.
- `ServerEntityComponent` gains `u32 goneTick`, 0 while alive. When the newest snapshot drops a replica, the apply
  sets `goneTick` to that snapshot's tick and removes the replica from `ServerEntityMap` at once. E5.7's destroy
  pass marks instead of destroying. `lastSeenTick` still says "listed in the newest snapshot".
- A gone replica blends toward its last sample and holds there. It never guesses forward (E6.5), or a dying boss
  would slide on for up to 100 ms.
- `DestroyGoneReplicasSystem` runs in Update after the blend, and destroys each replica whose `goneTick` the render
  time has reached.
- If the server reuses the index, the new replica takes the map slot while the old one lives on until its
  `goneTick`. The old replica no longer needs the map, and E5.8's version check keeps the two apart.
- An entity that lives less than one frame of render time can be shown and destroyed in the same frame, and is
  never drawn. E7's projectiles live much longer.
- A clock reset (E6.4) shows or destroys many replicas at once. A reset is a jump anyway.
- **For E7:** a client's own shot appears only after the round trip plus 83 ms. Unity's answer is a predicted
  spawn matched to the server's entity later, which ROADMAP.md, Networking row 8 names for projectiles. E7's
  design decides whether the boss fight needs it.

### E6.7. Splitting `ApplySnapshotSystem`

**Settled, 2026-12-04.**
- **"Replica"** names a client entity that mirrors one server entity, in E6's text and new names from here on.
  E5's notes keep "copy". Rejected: bevy_replicon's "remote", which needs a second word; Unity's "ghost", which
  reads as an enemy in a survival game; Unreal's "proxy", from memory, which is vaguer. The server marks an
  entity with `ReplicatedComponent`, and the client holds its replica. `ServerEntityComponent` and
  `ServerTransformHistoryComponent` keep their names: they say what they hold.
- The client's Update runs, in order:
  1. `GNSClientConnectionEventSystem`, unchanged.
  2. `ClientNetMessageReceiveSystem`, unchanged.
  3. `ApplySnapshotSystem`: every snapshot into the histories, oldest first; creates hidden replicas; marks gone
     ones.
  4. `AdvanceRenderTickSystem`: moves the clock (E6.4).
  5. `InterpolateReplicasSystem`: writes each replica's `TransformComponent` by blending, guessing or holding
     (E6.5).
  6. `ShowSpawnedReplicasSystem` (E6.6).
  7. `DestroyGoneReplicasSystem` (E6.6).

  Systems 4 to 7 are added in `BossFightScene`'s client branch.
- The clock and the sampling are free functions on plain values (STATE.md rule 9), so the tests run them with no
  World:
  - `net/RenderClock.h`: `RenderTick` and `AdvanceRenderTick(RenderTick&, const NewestSnapshotTick&, float
    deltaSeconds)`.
  - `game/ServerTransformHistory.h`, named after `ServerTransformHistoryComponent`, so it never reads as part
    of `PreviousStepTransformComponent`'s local blend: `HistorySlot(tick)`, `WriteSample` and
    `SampleHistory(history, renderTick, fraction, gone, TransformComponent& out)`,
    which returns `Blended`, `Guessed` or `Held`, so the system counts each for E8 without knowing how the
    sampling works.
- Rejected: the prototype's one system for the clock and the blend. It breaks one job per class (WORKFLOW.md rule
  8), and its clock can only be tested through a World.
- Only `InterpolateReplicasSystem` writes a replica's transform after creation. The apply writes it once, from
  the first sample. The history is the replica's truth (E6.2, names).
- Local entities are not touched here. Their blend lives in `DrawRenderablesSystem`, by `FixedStepAlpha` (E6.2).
- `LastSnapshotTick` becomes `NewestSnapshotTick { u32 tick; bool arrivedThisFrame; u32 droppedOld; }`, the
  newest tick received plus the flag the clock reads. The prototype's separate `SnapshotArrival` merges in.
- The apply collects a new replica's samples from all of the frame's snapshots, then creates it once (E6.3's
  trap). The prototype ran this way and showed no duplicates.
- Shows and destroys play back at the end of Update, before Extract, so they take effect in the same frame. A
  replica created in step 3 is only reserved, so step 6 sees it the next frame, while it is hidden anyway.
- The prototype (`proto/e6-render-clock`) is a reference for steps 3 to 5. Vakarian writes the engine code.

### E6.8. The checks

**Settled, 2026-12-04.** Claude writes the checks after Vakarian's code is in, and asks before each write.
- **E5's jitter as a number.** Raw drawing fails on a **frozen frame** (no new tick arrived) and a **skipped
  frame** (two or more new ticks arrived). E6 fails on a **held frame** (`SampleHistory` returned `Held`) and a
  **reset**. Each frame's case is already known, so the counts need no state per replica.
- `InterpolateReplicasSystem` prints one line a second:
  `[Replicas] blend on | gap 4.4 | rate 0.99..1.01 | blended 160 guessed 0 held 0 | resets 0 | raw frozen 0 skipped 0`.
  E8 folds it into its stats line, and its "snapshot age" is this gap.
- **`PhysicsTests`:** E6.1's list for `Lerp` and `Slerp`.
- **`EcsTests`**, which already builds `FixedStep` and `DrawRenderablesSystem`: `Alpha()` after a reset, after
  half a step, and below 1 after the loop; `StorePreviousStepTransformSystem` copies the transform; the draw
  blends an opted-in entity by the alpha and draws a plain one raw; an alpha of 1 (Ctrl+I off) draws the current
  step.
- **`ReplicationTests`, the clock:** the simulation's schedules in C++ with a fixed seed. On time keeps the rate
  at exactly 1; jitter keeps it within 0.85 to 1.1; time never moves backward; a 50 ms slowdown settles within
  1 s with no overshoot past 0.5 ticks, which catches the bad tuning mix from E6.4's sweep; 5% loss starves
  nothing at a delay of 5; an error over 30 ticks resets; the clock survives the `u32` wrap.
- **`ReplicationTests`, the history and the systems:**
  - `SampleHistory`: a blend in the middle; a guess past the newest sample up to 6 ticks, then a hold; a gone
    replica holds without guessing; one sample holds; a stale ring slot is ignored.
  - The apply: two snapshots in one frame both reach the history; a new replica listed in both gives exactly
    one replica; a late snapshot fills its hole; a too-old one counts in `droppedOld`; an unlisted replica gets
    `goneTick`, stays alive and leaves the map; a reused index leaves two entities, one in the map.
  - Show and destroy: a replica stays hidden until its first tick, and is destroyed at its `goneTick`.
- **`NetTests`:** replicas carry a history, and the existing "one per player" checks hold. NetTests runs no
  clock, so it checks for no renderable until the clock systems run. It stays on a clean network, because its
  checks are exact.
- **The fake-network switch moves here from E8,** because this check is its first reader: a client flag
  `--fake-network lag,jitterAverage,jitterMax,loss` (ms, ms, ms, %), set through GNS's `FakePacketLag_Recv`,
  `FakePacketJitter_Recv_*` and `FakePacketLoss_Recv`. GNS tests itself the same way
  (`tests/test_connection.cpp`). Its header calls these settings global, so in one process they hit every
  connection. GNS draws its own random numbers on real time, so a check under it asserts ranges, never exact
  counts.
- **`scripts/check-interpolation.ps1`:** a server and one client, 10 s with the blend on, then Ctrl+I and 10 s
  raw, in three passes:

  | pass | network | pass rule |
  |---|---|---|
  | clean | loopback | 0 held and 0 resets with the blend on; raw shows frozen or skipped frames |
  | home | `--fake-network 30,5,30,0` | held at most 1%, 0 resets |
  | bad wifi | `--fake-network 60,15,80,2` | no rule: prints the numbers, since starving is expected (ROADMAP.md, Networking row 11) |

  Plus exit 0, 0 leaked blocks and no `[WARNING]`. The raw count proves the check can see jitter: a pass on a
  perfectly even line would prove nothing. Loopback has jitter too, since 60 Hz ticks beat against a faster
  screen. The 1% is a guess from the prototype's home runs, and the first real runs set it. How useful the
  fake-network passes are gets judged during the build.
- `check-snapshot.ps1` must still pass. Replicas now appear 83 ms later, and its waits are seconds long.
- **For E8:** its "done when" says unreliable snapshots skip a frame under loss. With E6, they no longer do,
  because E6.4 and E6.5 hide the losses. E8's design rewrites that line, and reuses `--fake-network`.

### What was built

- **E6.1.** `include/math/Interpolation.h` holds `MATH::Lerp`, `MATH::Slerp` and
  `MATH::kSlerpLerpThreshold`. `include/core/TransformBlend.h` holds `BlendTransforms`.
  `VMath::lerp` and `QMath::slerp` are deleted.
  - `Slerp` keeps its own threshold instead of the library's `kVeryCloseToOne`, though both are 0.9999.
    `PMath` uses `kVeryCloseToOne` to test parallel planes, and tuning that test must not move the
    point where `Slerp` switches to lerp.
  - In the same change, `VERY_SMALL` became `MATH::kVerySmall` and `VERY_CLOSE_TO_ONE` became
    `MATH::kVeryCloseToOne`, so `ConstantsConversions.h` holds no macros.
- **E6.2.** `FixedStep::Alpha()`, the `FixedStepAlpha` resource (`core/time/FixedStepAlpha.h`),
  `PreviousStepTransformComponent` (`core/Components.h`) and `StorePreviousStepTransformSystem`
  (`core/systems/`). `DrawRenderablesSystem` runs a `blended` and a `raw` query. `Application` sets
  the alpha after the Fixed loop, and Ctrl+I sets `blendFixedSteps`.
  - The opted-in entities: `BossFightScene`'s player and boss, `ShootSystem`'s projectiles, the six
    `PhysicsScene` shapes and the Pacing Scene's fixed-step row. Each spawn passes the same
    `TransformComponent` to both components.
  - `SpawnBoss` and `ShootSystem` add the component on the server too, which never reads it. 40
    bytes an entity keep both spawn sites free of role checks.
  - `BossFightScene` registers the store system for every role except the server.
  - `SlideRightSystem`'s wrap resets the previous step to the new transform, as designed. It reads
    the column as a possible `nullptr`, because the frame-step row shares the system.
- **E6.3.** `ServerTransformSample`, `kServerTransformHistorySlots = 8` and
  `ServerTransformHistoryComponent` in `game/ReplicationComponents.h`, with `static_assert`s on 32 and
  256 bytes. `tick = 0` as a default matches a new row's zero bytes, so an empty slot reads the same
  either way. Nothing writes or reads the history yet: steps 4 and 5 add the slot function, the
  sample and the apply.
- **E6.4.** `net/SnapshotInterpolationClock.h` holds the `SnapshotInterpolationClock` resource,
  `kInterpolationDelayTicks = 5` and `AdvanceInterpolationTick`, which returns an
  `InterpolationClockStep { rate; reset; }` for the stats line. No system calls it yet. Changes from
  the design:
  - The names: `SnapshotInterpolationClock` instead of `RenderTick`, and its field
    `interpolatedTick`. E6.7's `NewestSnapshotTick` is `MaxSnapshotTick { maxServerTick; droppedOld; }`
    in `net/Tick.h`.
  - The clock keeps `measuredServerTick`, the newest tick it last measured against, instead of an
    `arrivedThisFrame` flag on the tick resource. A new snapshot is one whose tick differs from it, so
    the apply needs no flag to clear each frame.
  - It takes the frame's length in server ticks (`deltaServerTicks`), so the caller converts seconds.
- **The apply (E6.3's write half, E6.6, E6.7 step 3).** `game/ServerTransformHistory.h` holds
  `ServerTransformHistorySlot` and `ServerTransformHistoryWriteSample`. `ApplySnapshotSystem` sorts the
  frame's snapshots oldest first and writes each one into the replicas' histories. It drops and counts a
  snapshot 8 or more ticks older than the max. New replicas collect their samples in a private `pending`
  list and are created once, hidden, with `PendingSpawnComponent { firstServerTick; kind; }`. A replica
  the newest snapshot misses gets `ServerEntityComponent::goneTick` and leaves the map. Changes from the
  design:
  - `ServerTransformSample::tick` is `serverTick`.
  - The marking runs only on a frame whose newest tick raised the max. A pending replica whose
    `lastSeenTick` is not the max is never created: it died within the frame, or a late snapshot listed
    one already gone.
  - After creation the apply never writes `TransformComponent`. Until step 6 adds the clock, blend, show
    and destroy systems, replicas stay hidden and still, and gone ones are never destroyed.
- **The sampling (E6.5, E6.7).** `ServerTransformHistorySample` in `src/game/ServerTransformHistory.cpp`
  returns a `ServerTransformSampleResult` of `Blended`, `Guessed` or `Held`. The header holds
  `kMaxExtrapolationTicks = 6` and the `static_assert` that 8 slots cover the delay plus 2 intervals.
  One pass over the slots finds the samples around now, the newest two and the oldest, as pointers.
  Every comparison uses the sample's offset from `interpolatedTick`, a small float, so the wrap and
  large ticks stay exact. It writes only position and orientation. No system calls it yet.
  - When now lands exactly on the newest sample, the guess branch runs with `t = 1`. It draws the
    sample exactly, but counts as `Guessed`.
- **The client systems (E6.6, E6.7 steps 4 to 7).** `AdvanceInterpolationTickSystem`,
  `InterpolateReplicasSystem`, `ShowSpawnedReplicasSystem` and `DestroyGoneReplicasSystem` in
  `game/systems/`, added after the apply in `BossFightScene`'s client branch, which also inserts the clock
  and `ReplicaStats`. Changes from the design:
  - `ReplicaStats` (`game/ReplicaStats.h`) is a new client resource: the clock system writes the rate and
    resets, and the blend system counts the samples, prints the line once a second and resets it. A
    resource is how two systems share numbers here.
  - The line's "gap" is called the **interpolation delay**, the measured value of
    `kInterpolationDelayTicks`: `[Replicas] Interpolation delay 4.3 | rate 1.00..1.00 | blended 495 guessed
    0 held 0 | resets 0`. Unity and Valve use the same name.
  - A gone replica's `Held` is not counted: it waits for its `goneTick`, which is not starving.
  - The blend skips replicas with `PendingSpawnComponent`, so a hidden one adds no holds.
- **The checks' code (E6.8).** The `--fake-network lag,jitterAverage,jitterMax,loss` client flag, Ctrl+I's
  side for replicas, and the raw counts. Changes from the design:
  - `ReadNetworkSettings` fills `NetworkSettings::fakeNetwork`, a `std::optional<FakeNetworkSettings>`. It
    throws when the flag comes without `--connect`, or on a wrong count of numbers, a decimal lag, a negative
    value, a `jitterMax` below `jitterAverage` or a loss over 100.
  - `NetworkLibrary::SetFakeNetwork` takes plain values, since `net` cannot include `core`. `Application`
    calls it right after it starts GNS. It also sets `FakePacketJitter_Recv_Pct` to 100. GNS's header gives no
    default for it, so an unset value would jitter some packets and leave the flag's average wrong.
  - `SnapshotInterpolationEnabled { on; }` (`core/time/`) is a new resource that `Application` sets every
    frame from `isSnapshotInterpolationEnabled`, which Ctrl+I switches. The print says "Snapshot
    Interpolation: On/Off".
  - With snapshot interpolation off, `InterpolateReplicasSystem` writes each replica's newest sample, the one
    at `lastSeenTick`, and counts no blended, guessed or held frame.
  - It counts raw frames in both modes, once a frame: no new tick is **frozen**, more than
    `kSnapshotIntervalTicks` new ticks is **skipped**. A late or repeated snapshot counts as frozen, since the
    max did not rise. The first frame after the clock starts counts nothing.
  - The line: `[Replicas] Snapshot Interpolation: on | Interpolation delay 4.3 | rate 0.99..1.01 | blended
    480 guessed 0 held 0 | resets 0 | raw frozen 181 skipped 2`.
- **Names and the switch, settled in the recap on 2026-12-09.**
  - **The two kinds are named render interpolation and snapshot interpolation.** Render interpolation
    draws local entities between the last two fixed steps. Snapshot interpolation draws replicas between
    server snapshots. "Blend" names only the math: `BlendTransforms`, `Lerp`, `Slerp` and the `Blended`
    result. "Server interpolation", "the replica blend", "the local blend" and "render time" are retired.
  - **Render interpolation is always on.** `Application` sets `FixedStepAlpha` to `fixedStep.Alpha()` with
    no switch, and Ctrl+I drives snapshot interpolation only. Vakarian had no reason left to turn render
    interpolation off. Its only check is now the E6.2 unit tests in `EcsTests`; the Pacing Scene has no
    before-and-after anymore.
  - Renames: `ReplicaStats` became `ClientReplicationStats` (`game/ClientReplicationStats.h`), its
    `blendOn` became `isSnapshotInterpolationEnabled`, `ServerInterpolationEnabled` became
    `SnapshotInterpolationEnabled`, and `blendFixedSteps` became `isSnapshotInterpolationEnabled`.
  - **The tag dictionary.** `include/core/IDEDocs.h` declares each doc tag as an empty struct in namespace
    `DOCS` with its description: `Netcode`, `Resource`, `SnapshotInterpolation` and
    `RenderInterpolation`. Comments write `@remarks @c DOCS::SnapshotInterpolation`, and Rider colours the
    name and links its description. Rider coloured the tag only with an empty definition, not a forward
    declaration. No file includes the header. `check-doc-tags.ps1` checks every `@remarks` tag against it,
    warns on an entry no comment uses, and prints the dictionary. WORKFLOW.md rule 13 holds the rules.

### What was checked

- **E6.1.** `PhysicsTests` 272 of 272, with 3 new cases: `Lerp` (5 checks), `Slerp` (11) and
  `BlendTransforms` (5). `t = 0` returns `a` exactly. `b` given as `-b` turns the shorter way, and
  `b = -a` does not spin. Both `Slerp` branches return length 1, and `t = 2` keeps turning at the
  same rate. `run-tests.bat` passes in all four configurations. `check-includes.ps1` fails on
  `core/TransformBlend.h` including `math` until the script learns the `math` module.
- **E6.2.** `EcsTests` 420 of 420, with 14 new checks:
  - `Alpha()` is 0 on a new clock and after a reset, and 0.5 after half a step. Over 500 uneven
    frames from 1 to 50 ms, it stays between 0 and 1 after each step loop.
  - The store copies the transform, falls behind after a move, and catches up on the next run.
  - At alpha 0.25 the opted-in entity draws at x = 1, between 0 and 4, while the plain one draws raw.
    Alpha 0 draws the previous step, and alpha 1, the Ctrl+I value, draws the current step.
  - The existing draw test now sets `FixedStepAlpha`, which `DrawRenderablesSystem` asserts on.
  `EcsTests` compiles `StorePreviousStepTransformSystem.cpp`. `run-tests.bat` passes in all four
  configurations. Vakarian ran the Pacing Scene with Ctrl+I: the fixed-step row stutters with the
  blend off and glides with it on.
- **E6.3.** `run-tests.bat` passes in all four configurations. The size `static_assert`s hold in x64
  and Win32, through `ReplicationTests`. No test of its own: the history has no behaviour until step 4.
- **The apply.** `ReplicationTests` 75 of 75. The E5 apply cases are rewritten for hidden creation,
  history writes and gone marks. New cases: two snapshots in one frame make one replica with both
  samples, and a boss listed only in the older one gets none; a late tick 11 after 12 fills its slot and
  keeps `lastSeenTick` at 12; tick 12 after 20 is dropped and counted, and 13 is written; a reused index
  marks the old replica and creates a new one. The wrap case skips tick 0, because a sample of tick 0
  reads as an empty slot. `NetTests` 66 of 66: the leave case counts live replicas, since the apply only
  marks. `run-tests.bat` passes in all four configurations. The game was not run: replicas stay hidden
  until step 6.
- **The sampling.** `ReplicationTests` 94 of 94, with 19 new checks, on histories that move one unit a
  tick along x:
  - Blends: midpoints between ticks, and across a lost tick 11 from 10 to 12.
  - Guesses: 2 ticks past the newest keeps the speed; 6 ticks past is still `Guessed`; 10 ticks past
    stops at the cap and returns `Held`.
  - Holds: a gone replica at its last sample, a single sample, before the oldest sample, and an empty
    history, which leaves the transform alone.
  - Halfway through a quarter turn about y is an eighth turn, and the scale stays as it was.
  - Across the wrap it blends from 0xFFFFFFFF to 1 and guesses past it.
  `ReplicationTests` compiles `ServerTransformHistory.cpp`. `run-tests.bat` passes in all four
  configurations.
- **The client systems.** `check-snapshot.ps1` passes: both clients draw the boss and both players, and A's
  player moves right in both windows. On loopback at 165 fps every line read `Interpolation delay 4.3 |
  rate 1.00..1.00 | guessed 0 held 0 | resets 0`, with `blended` at 3 replicas a frame. Client B's count rose
  as A's player was shown and fell when A left. The delay sits under 5 because it is a sawtooth, highest when
  a snapshot lands.
- **The clock, show and destroy.** `ReplicationTests` 123 of 123, with 29 new checks. The clock runs in a
  frame-by-frame simulation with a fixed-seed schedule:
  - It waits for the first snapshot, then places itself 5 behind, which is not a reset.
  - On time, one frame a tick, the rate stays exactly 1 for 10 s.
  - At 144 fps with 30 ms latency and up to 2 ticks of jitter: the rate stays within 0.95 to 1.05 after 2 s,
    time never moves backward, and no frame starves.
  - A 50 ms slowdown pushes `averageError` to -1.97. It peaks at +0.08, so it never overshoots past 0.5, and
    stays within 0.12 from 1 s after the slowdown.
  - At 5% loss with 1 tick of jitter, no frame starves over 10 s.
  - A jump of 20 ticks steers, and a jump of 100 resets to 5 behind.
  - 600 frames across the `u32` wrap keep the rate at exactly 1.
  A client World with the four systems shows a replica on the frame the clock reaches its first tick, then
  draws it at the clock's tick; it destroys a gone replica on the frame the clock reaches its `goneTick`, and
  never counts its waiting holds. `ReplicationTests` compiles the clock and the four systems.
  `run-tests.bat` passes in all four configurations.
- **A stale build, 2026-12-09.** The first run of the step 7 code crashed both programs with an access
  violation. `SceneManager.obj` and `ServerApplication.obj` dated from 2026-12-04, so they still used the
  `NetworkSettings` from before `fakeNetwork`, and the program held two layouts of one struct. The server
  printed a garbage fake-network line with no flag given. A `--clean-first` build fixed it. Why MSBuild
  missed the header is not known.
- **The checks (E6.8).** `ReplicationTests` 158 of 158, with 35 new checks. It now compiles
  `NetworkArguments.cpp`, and the test client inserts `ServerInterpolationEnabled`.
  - With the blend off, a replica jumps to its newest sample at x = 111, keeps it on a frame with no
    snapshot, and counts nothing. Switched back, it draws at the clock's tick again.
  - The counts: the first frame counts nothing; one new tick counts nothing; no new tick is frozen; two in
    one frame or a jump of four is skipped; a repeated or late tick is frozen; the counts run with the blend
    off too. A second of raw frames prints one line that starts with `blend off`.
  - The flag: 18 checks, among them the values of `30,5,30,0`, decimals, the flag before `--connect`, a loss
    of exactly 100, and each rejection above.
  `run-tests.bat` passes in all four configurations. `check-includes.ps1` passes on 250 files.
  `scripts/check-interpolation.ps1` passes. It runs 8 s with the blend on after a 4 s warm-up, then 9 s raw,
  at about 240 fps:

  | pass | blend on | raw |
  |---|---|---|
  | clean | delay 4.3, rate 0.99..1.01, 0 guessed, 0 held, 0 resets | 1,613 frozen, 0 skipped |
  | home `30,5,30,0` | delay 4.3, rate 0.99..1.01, 0 guessed, 0 held, 0 resets | 1,629 frozen, 24 skipped |
  | bad wifi `60,15,80,2` | delay 4.0, rate 0.98..1.02, 2 guessed, 0 held, 0 resets | 1,750 frozen, 102 skipped |

  Even bad wifi holds no frame: its jitter averages 15 ms, well under the 83 ms buffer. So the 1% rule for
  home has slack. The first real runs on a real network will set it. `check-snapshot.ps1` still passes.
  `check-doc-tags.ps1` warned on `@remarks @c Resources @c NET`, because it read the line as one tag.
  It now ends a tag at the next `@c`, and its one warning left is the new `@par Server Only` tag.
- **After the recap's renames, 2026-12-09.** `ReplicationTests` and `check-interpolation.ps1` follow the new
  names. `run-tests.bat` passes in all four configurations: `ReplicationTests` 158 of 158, `EcsTests` 420 of
  420, `NetTests` 66 of 66. On a clean Debug build, `check-interpolation.ps1` passes all three passes, with 0
  held and 0 resets in each; bad wifi read delay 3.8, rate 0.97..1.02 and 6 guessed. `check-snapshot.ps1`
  passes.

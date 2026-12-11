# Knight prototype: can the engine make a Hollow Knight-like game?

**Date:** 2026-11-11. Branch `prototype/knight`, worktree `../2026_GameEngines5-knight`, cut from main at
bfbecc3, not committed. Throwaway code: the plan designs the real version.

## The answer

The engine can run the game. It cannot make the game look like Hollow Knight.

The ECS, the fixed step and the systems carried every core move with no engine change. Each system
cost under 0.05 ms a frame on average in Debug. The renderer is the gap. It draws lit, opaque meshes
only. It has no sprites, no transparency, no screen-space HUD and no text, and the game has no sound.

## The game

F4, or `GameEngines5.exe 3`. A side-on level, 110 by 30 tiles, in five sections:

1. A crawler on flat ground.
2. A spike pit too wide to jump. Jump, then dash.
3. A shaft. Wall jump up to a bench.
4. A spike field too wide to cross. Pogo on the spikes with a down-slash.
5. An arena with two crawlers, two flyers and a second bench.

| key | does |
|---|---|
| A, D or arrows | run |
| Space or Z | jump. Release early for a short jump |
| J or X | nail. Hold W to swing up, S in the air to swing down |
| K or C | dash |
| H | focus: hold to turn 33 soul into one mask |
| V | collision boxes on and off |
| 1 to 5 | test keys: put the knight at the start of a section |
| 0 | test key: full soul, two masks |

Moves in the game: coyote time, a jump buffer, a variable jump, wall slide, wall jump, dash, a
three-way nail with recoil, pogo, soul, focus, five masks, hit stop, screen shake, a flicker while
invulnerable, spikes that send the knight back to safe ground, benches, and death back to the bench.

## Files

- `include/game/KnightComponents.h`: `Box`, `Solid`, `Hazard`, `Backdrop`, `PlayerIntent`, `Player`,
  `Enemy`, `Crawler`, `Flyer`, `Particle`, `Bench`.
- `include/scenes/KnightScene.h`, `src/scenes/KnightScene.cpp`: the scene, the map and its ten systems.
- `assets/textures/solid_*.png`: eight copied from the shooter prototype, plus `solid_navy.png` and
  `solid_stone.png`, made with a PowerShell script.
- `scripts/run-game.ps1`: copied from main, where it is not committed yet.

Engine change: one row in the scene table in `Application.cpp`. Nothing else in the engine changed.

## What worked

1. **Systems and phases.** Ten systems: one in Update reads input, six in Fixed run the game, three in
   Extract draw it. Movement in the 1/60 s Fixed step made jump height the same at any frame rate.
2. **`CreateEntity` in one step.** Particles and deaths went through the command buffer. The run made
   8 archetypes, 1 of them empty. The shooter on the old engine made 41, 36 of them empty.
3. **`Query` with a `none` mask.** The world draw system skips the knight with
   `MaskOf<Player>()` as the excluded mask.
4. **A perspective camera as 2.5D.** The camera looks down -Z at the play plane. A wall and pillars
   behind the plane give depth with no extra work.
5. **Debug lines for hitboxes.** `AddWireBox` drew every collision box with V.
6. **The checks.** The profiler table, the leak report and the frame arena report came free with the
   scene. Every run: exit code 0, no warnings, no errors, 0 leaked blocks, 0 frame-arena requests
   fell to the heap.

## What did not work

Most important first.

1. **No sprites.** Hollow Knight is drawn from sprite sheets. The renderer has no textured quad, no
   alpha blending, no back-to-front sort, no frame inside an atlas, no flip and no animation. The
   knight here is six boxes.
2. **Scale is uniform.** `Transform` cannot stretch a cube into a platform. The game added a `Box`
   component and its own draw system, because `DrawRenderablesSystem` would draw every platform as a
   1 m cube. This is the third prototype to copy the draw loop: the shooter, the space flight, and
   now this one. The normal matrix also depends on uniform scale (STATE.md, rule 10). It only works
   here because every box is axis-aligned.
3. **No HUD.** The masks and the soul vessel are world boxes 4 m in front of the camera. The draw
   system finds the camera's position by negating the view matrix's translation. That only works
   because the camera never turns. The HUD is lit by Phong, so a fill light sits behind the camera
   to light it. There is no text at all.
4. **Colour needs a texture.** Still true. Ten 4x4 PNGs exist only to give ten colours, and two of
   them were made for this run.
5. **No 2D collision.** The physics module has rays and rigid bodies. A platformer needs a box that
   moves and stops on contact, and overlap tests. The game wrote both: `MoveAndCollide` moves x, then
   y, and pushes out of any solid. With 77 solid boxes and no broadphase, `PlayerMove` averaged
   0.011 ms in Debug.
6. **No level format.** The map is `Fill` calls in code. Each run of tiles in a row becomes one box.
   A real level needs a file (a tile map from an editor), and file I/O is not started.
7. **No world-wide state.** Hit stop must freeze every Fixed system. The freeze timer lives on the
   `Player` component, so every Fixed system looks up the knight first just to read it. A time scale
   in `FixedStep`, or a world resource that holds one value, would fix that.
8. **Presses reach Fixed one frame late.** The loop runs Fixed before the Update phase, and presses
   are only safe to read in Update (STATE.md, rule 8). So the jump press reaches the jump code in the
   next frame. That is one frame of delay: about 4 ms at 240 fps and 17 ms at 60 fps. These numbers
   are the frame times, not a measurement of input delay. The game's jump buffer hides it. A latch in
   `InputState` that holds a press until the next Fixed step reads it would remove it.
9. **Four lights.** The lantern, the HUD fill and two room lights used all four. Hollow Knight rooms
   glow in many places. A fifth light throws.
10. **No sound.** Hollow Knight leans on sound for hits and timing. Not tested.

Smaller ones:

- The registry printed 7 notes because four Fixed systems write `Player`. That is correct for a single
  thread, but it is noise.
- The scene table holds F1 to F4, and this scene took the last key.

## What most needs changing

The order a Hollow Knight-like game would need them:

1. A sprite path: an unlit, alpha-blended quad, a frame inside an atlas, a flip, sorted back to front.
   Animation on top of it.
2. Non-uniform scale in `Transform`, with an inverse-transpose normal matrix, so one draw system draws
   everything.
3. A screen-space overlay pass: an orthographic camera, unlit, with text.
4. A kinematic box mover and overlap queries in the physics module, plus tile map collision.
5. A colour in `MaterialDesc`.
6. A time scale for hit stop and slow motion.
7. A press latch in `InputState` for Fixed.
8. Loading a level from a file.

Items 1 and 3 are renderer work. Items 4 and 6 are small, and the prototype code shows their shape.

## What the build found in its own game code

- **A one-step slash missed the pogo.** The first nail checked hits on a single Fixed step. A falling
  knight crosses the reach in about 0.1 s, so the down-slash almost never landed. The slash now stays
  active for 0.12 s and follows the knight. Each swing hits each enemy once and bounces once. Two
  pogos in a row landed after the change.
- **A pogo must beat the spikes in the same step.** The hurt system runs after the attack system, and
  ignores spikes for the step a bounce starts.

## What the build checked

Debug, `scripts/run-game.ps1 -Scene 3 -StartWait 9000`, five runs. Each run: exit code 0, 0
`[WARNING]`, 0 `[ERROR]`, 0 asserts, 0 leaked blocks, 0 frame-arena requests fell to the heap.

| move | fired in a run |
|---|---|
| jump | yes |
| wall jump | 12 in a row, up the shaft to the bench |
| dash | yes |
| nail hit and kill | yes: 3 hits, 1 kill in one run |
| pogo off spikes | 2 in a row |
| spikes back to safe ground | yes |
| enemy contact, knockback | yes |
| focus heal | 2 heals in one hold |
| bench refill and respawn | yes |
| death back to the bench | yes |

Per-system timings, one Debug run, mean per call: `Knight DrawWorld` 0.048 ms, `Knight EnemyMove`
0.021 ms, `Knight PlayerMove` 0.011 ms, every other Knight system under 0.005 ms. `MakeDrawList`
averaged 0.080 ms. One run, so about 8% noise.

The script found two limits of its own. With the default 4 s start wait, the Debug game missed the
first steps. A 9 s wait worked; the real start time was not measured. A hold lasts longer than its number says, so a single
timed down-slash missed. Many short presses in a row worked.

## What Vakarian should look at

- The feel: run speed, jump height, the short jump, the dash distance. Every value is a constant at
  the top of `KnightScene.cpp`.
- The pogo field by hand. The script only got two bounces.
- The wall jump: does the 0.16 s lock on the side input feel sticky?
- The camera lead and ease.

## Not tested

- Release.
- Hand play. Only the script played.
- Many enemies. The level has 8, so collision cost never showed.

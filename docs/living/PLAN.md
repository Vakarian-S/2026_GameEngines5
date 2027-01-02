# Plan

**Last updated:** 2026-12-31.

This initiative builds the fight of the survival game. Characters walk, aim, block each other, attack and
play their animations. It has two halves. The attack half decides what happens. The animation half shows
it. The attack half never reads a clip, a pose or a model, so a server and a test can run a fight with no
character files.

The numbers and decisions come from the `prototype/animation` branch, unless a line says otherwise.

## Epics

| # | epic | half | done when | stage |
|---|---|---|---|---|
| E1 | Walk and aim | attack | the player walks one way, aims another way, and walks backward slower | done, `54082af` |
| E2 | 2D collision | attack | characters block each other and slide along invisible walls | done, `0384e94` |
| E3 | Abilities and damage areas | attack | one function answers "who is inside this shape?", and the attack tests pass with no model loaded | outline |
| E4 | Load a character | animation | the brute stands on the island in its rest pose | done, `6c494e6` |
| E5 | Play idle on screen | animation | the brute plays its idle clip on the island, and its shadow follows | designed |
| E6 | Play the other clips | animation | tests pass for blending and two layers, and the brute runs on screen | outline |
| E7 | Show the attack | both | the clips follow the attack's clock, and the waist twists | outline |
| E8 | Hold a weapon | animation | a weapon follows the hand joint | outline |
| E9 | 2D spatial partitioning | scale | E3's function gives the same answers and costs less | outline |
| E10 | On-hit effects | animation | a character that gets hit flashes, squashes and freezes its pose, and your camera shakes a little when you get hit | designed |

E3 needs E1, because an attack needs to know where the character faces. E4, E5 and E6 go in that order, and
they can start at any time. E7 needs E3 and E6. E8 needs E5. E9 waits until a profile of a real fight asks
for it. In E10, the shader part of the flash can start now, the freeze needs E7, and the rest needs E3.

| stage | meaning |
|---|---|
| outline | the idea and its reason, from ROADMAP.md, not designed yet |
| designed | the tasks and decisions are written, ready to build |
| done | built, recapped and committed, with the commit hash |

An outline epic below has no task table yet. Its "Settled" list holds what the prototype already answered,
and its "Open" list holds what the design talk must answer.

---

## E1. Walk and aim

**The problem.** The player on the island never turns. `MovePlayersSystem` writes the velocity and nothing
writes the orientation. The arrow keys already fill `PlayerCommandComponent::aimDirection`, but only the
guns of the boss fight read it.

| task | title |
|---|---|
| E1.1 | A component with the goal direction and the backward flag |
| E1.2 | A system that turns characters toward their goal |
| E1.3 | A system that picks the goal from the command |
| E1.4 | Walk backward slower |
| E1.5 | Turn the player on the tutorial island |

The left stick walks and the right stick aims. On the keyboard, that is WASD and the arrow keys. The design
page has a robot that runs these rules: https://claude.ai/artifact/LC37SF8j4hf9r3MvnWzmER

### E1.1. A component with the goal direction and the backward flag

`FacingComponent` in `game/Components.h` holds the goal direction and `isWalkingBackwards`. The goal starts at
(0, 0, 1).

- **Chose to store only the goal over a T or a current angle,** because `TransformComponent.orientation` already
  holds the current rotation. A new key in the middle of a turn then needs no restart.
- **Chose a direction over an angle,** because the attack cone of E3 needs a direction, and the backward check is
  then one dot product.

### E1.2. A system that turns characters toward their goal

`RotateCharactersSystem` in `game/systems`. It turns the orientation toward the goal of `FacingComponent` with
`MATH::ExponentialDecay` at 15 per second. It reads no command.

- **Chose two systems over one that also picks the goal,** because a turret has no command. Its own system writes the
  goal, and this one turns it. With one system, the turret would have to fake an input.
- **Chose the torso over the feet for the orientation,** because attacks can then read it with no animation, and
  the snapshot already sends it. The demo stored the feet. E7 adds the feet and the waist twist.
- **Chose a system of its own over turning inside `MovePlayersSystem`,** because some things move and never turn,
  such as the player of the boss fight.

### E1.3. A system that picks the goal from the command

`ChooseFacingSystem` in `game/systems`. The goal is the aim, or else the walk, or else the last goal.
`isWalkingBackwards` turns on past 105 degrees between the walk and the goal, and off below 80. It keeps its value in
between, and it is off when the character stands.

- **Chose the goal over the orientation for the backward check,** because the orientation lags behind, and a quick
  turn around would count as a step backward.
- The check normalizes `moveDirection` first. The demo's enemies scale it by their chase speed, and a dot product
  equals a cosine only when both directions have length 1.
- An enemy that never aims faces where it walks. It moves the new way at once, and its body catches up in about
  0.2 s.
- On the keyboard, sideways is exactly 90 degrees, which is between the two limits. The player then goes sideways
  at the speed it had before.

### E1.4. Walk backward slower

`MovePlayersSystem` walks at 0.75 of the speed when `isWalkingBackwards` is on. That is 4.5 m/s on the island, down
from 6. An entity with no `FacingComponent` moves as before.

- **Chose E1 over waiting for the animation in E7,** because it is a movement rule that the server runs, and it
  needs no model.

### E1.5. Turn the player on the tutorial island

The player gets the component. The order in Fixed is `StorePreviousStepTransform`, `ChooseFacing`,
`RotateCharacters`, `MovePlayers`, `UpdatePosition`, `ResolveCollisions2D`. The choice comes first, so the turn and the
move read the goal and the flag of the same step.

- **Chose +Z as the front of every character,** because `Collision2D.cpp` and the brute's skeleton already use it.
  `puckbot_full.obj` faced -Z, so the mesh was turned by 180 degrees. In the boss fight, which turns nobody, the
  puckbot's barrel now points down the screen.

### What was built

- **E1.1.** `FacingComponent` in `game/Components.h`, with `targetDirection` and `isWalkingBackwards`.
- **E1.2 and E1.3.** `RotateCharactersSystem` and `ChooseFacingSystem` in `game/systems`.
- **E1.4.** The backward rule in `MovePlayersSystem`. It reads `FacingComponent` with `TryColumn`, so the query still
  matches the player of the boss fight.
- **E1.5.** The two systems and the component in `TutorialIslandScene`, and the turned `puckbot_full.obj`. The dummy
  has no `FacingComponent`, because it never turns.
- **Added.** `MATH::Dot` for `Vec3` in `math/VectorMath.h`. The engine's calls to `VMath::dot` now use it.

### What was checked

`scripts\run-tests.bat` passes in all four configurations, with 32 checks in the new `FacingTests`. Seven bugs, put
into a scratch copy one at a time, each made at least one of those checks fail.
A run with `scripts\run-game.ps1` aimed right, walked up, and walked down while it aimed up. The player faced the
right way each time, with no warnings, errors or leaks.

## E2. 2D collision

**The problem.** The player walked through the dummy, the ruins and the trees. The game ignores height, so
collision needs only flat shapes on X and Z.

| task | title |
|---|---|
| E2.1 | Flat shapes: overlap and push |
| E2.2 | Push characters out of each other and out of walls |
| E2.3 | Invisible walls on the tutorial island |
| E2.4 | Draw the flat shapes |

### E2.1. Flat shapes: overlap and push

For each pair of circle, rectangle and cone: whether they overlap, and the shortest push that separates them.

- **Chose the exact cone over 8 straight pieces,** because the pieces gave pushes that were wrong by up to
  5.7 cm. A throwaway comparison on 4,000 random placements per pair measured it. The exact cone was also
  faster against a rectangle and against a cone.

### E2.2. Push characters out of each other and out of walls

One system in Fixed, after the movement.

- **Chose "you cannot move here" over mass and momentum,** because a standing character must never be shoved.
  The character that walks into another one takes the push.
- **Chose walls last in the list over a priority number,** because a character between a round wall and a
  standing character ended up inside the wall. A body with no `VelocityComponent` is a wall. If some characters
  must win over others later, that rule goes in `PushShareOfA`.

### E2.3. Invisible walls on the tutorial island

- **Chose walls placed by hand over a collider per prop,** because one big wall covers a group of trees.

### E2.4. Draw the flat shapes

Wires on the ground for the three shapes. C shows and hides them.

### What was built

- **E2.1.** `Overlap`, `ComputePenetration` and `ToPlane` in `physics/Collision2D`, and the three flat colliders in
  `physics/Components.h`.
- **E2.2.** `ResolveCollisions2DSystem`.
- **E2.3.** `kSceneWalls` in `TutorialIslandLayout.h` with 66 walls, `SpawnWalls`, and a dummy to walk into.
- **E2.4.** `AddWireCircle`, `AddWireRectangle` and `AddWireCone`, drawn by `DrawCollidersSystem`.
- **Moved to E3.** The function that answers "who is inside this shape?" and the 2D projectile check, because
  nothing calls them before the attacks exist.
- **Not built.** The edge of the island has no wall, so the player can walk off.

### What was checked

`scripts\run-tests.bat` passes in all four configurations, with 325 checks in `PhysicsTests` and 86 in
`PhysicsSystemTests`. A run with `scripts\run-game.ps1` walked into the dummy and the lagoon wall, with no
warnings, errors or leaks.

## E3. Abilities and damage areas

**The problem.** Main has one attack: a projectile that `ApplyProjectileHitsSystem` checks as a 3D sphere. In
the prototype, the animation clip decides when a swing starts, hits and ends, so an attack cannot run without
a model.

**Settled**

- The attack owns a clock that goes from 0 to 1, and the animation reads it. The cost is that the hit moment
  must match the clip, and one test per character can check that.
- The hit moment is a fraction of the swing, so attack speed needs no other change.
- A swing takes 0.8 s and hits at 0.48 of it. It reaches 2.4 m, and 60 degrees to each side.
- A swing locks the aim and slows the walk to 30%.
- A swing hits when it touches the 1.3 m body circle, and it hits each enemy once.

**Proposed**

- Every attack creates a `DamageArea` entity at its hit moment. One system finds who the area touches and
  writes a list of hits. A second system applies the damage, so the formula lives in one place.
- A swing, a grenade, a boss slam, a poison cloud and a damaging dash then all use the same path.

**Open**

- What changes a hit: armour, damage types, or the attacker's stage. Critical hits are out for now.
- Which data describes an attack, so the dash and the projectile can use it too.
- An area that the command buffer creates exists one step later. The ability can create it one step early.
- Whether a wall stops a projectile. Water should stop walking and let a shot pass.
- Whether a fast dash can jump over a thin wall. The thinnest wall today is 0.5 m.
- How big the circle that blocks is. The player's is 1.0 m today, and the prototype's notes suggested 0.7 m.

## E4. Load a character

**The problem.** The engine loads only OBJ files, and OBJ cannot store a skeleton or clips.

| task | title |
|---|---|
| E4.1 | Pass the real vertex count to the BLAS |
| E4.2 | Convert a GLB to `.vknmodel` |
| E4.3 | Read a `.vknmodel` into memory |
| E4.4 | Turn a path into handles |
| E4.5 | Draw one mesh with several materials |
| E4.6 | Put the brute on the island |
| E4.7 | Give each entity a team colour |

The design page loads the brute from this format, and it can break the file to show each error:
https://claude.ai/artifact/ShsJaeZr4DXTQjppyGZeXR

### E4.1. Pass the real vertex count to the BLAS

`Mesh` in `AssetStore.cpp` casts the vertex count to `uint_fast8_t`, which holds 255 at most. The brute's 3,472
vertices become 144. Every bigger mesh gives its BLAS a wrong count. A BLAS (bottom level
acceleration structure) is the tree that the shadow rays search.

### E4.2. Convert a GLB to `.vknmodel`

`scripts/convert-models.py` turns each GLB in `models/` into a `.vknmodel` and a texture in `assets/models/`. The top of
the script describes the layout.

- **Chose a converter over `cgltf` in the engine,** because the prototype's converter already worked, the engine needs no
  new library, and a file with an unsupported feature stops before the game sees it. The cost is one command after each
  export. Daily exports from Blender would overturn this.
- **Chose a list of submeshes over the prototype's two fixed materials,** because the stage 10 characters have a third
  material, "glow". A submesh is a name, a colour, a roughness, a metallic value, an emissive colour and a range of
  indices. Two flags say if it has a texture and if it takes the team colour.
- **Chose to keep the roughness, the metallic value and the emissive colour over only the base colour,** because the GLB
  has them, and without the roughness somebody must guess one shininess for every character. The first converter dropped
  them. The engine reads only the roughness in E4. The shader cannot use the other two yet.
- **Chose a version number in the header over none,** because an old file would load as garbage after a format change. The
  number stays at 1 while the format is still in progress, so convert again after each change until then.
- **Chose to keep the GLB in git, outside `assets/`,** because CMake copies all of `assets/` next to the game. With the
  GLB in git, `--check` can convert again and find an old result.
- **Chose the JPEG inside the GLB over the separate PNG,** because one source file cannot disagree with itself, and it is
  a third of the size. The PNG is the better source once textures get compressed for the GPU.

### E4.3. Read a `.vknmodel` into memory

`LoadModelFile` in `core/LoadVKNModel.h` takes the bytes of a file and a name for the error messages. It returns the
vertices, the weights, the indices, the submeshes, the texture name, the skeleton and the clips. It throws when the file
is not a `.vknmodel`, has another version, ends too early, has bytes left over, or names a vertex or a joint that does
not exist.

- **Chose to load the skeleton, the weights and the clips now over only the mesh,** because the prototype proved their
  shape. The cost: a wrong clip can hide until E5 plays it.
- **Chose a loader that takes bytes over one that opens the file,** because a test can then break the bytes in memory.
  `PATHS::ReadFile` reads the file. The code moved there from `Pipeline`, so it exists once.
- The loader compares each count with the bytes that are left before it uses the count. `firstIndex + indexCount` can pass
  the biggest `uint32`, so the loader subtracts there.
- `Vertex` lives in `vulkan/`, and `core` may not include it. The loader has its own 32-byte vertex, and a
  `static_assert` in the store compares the two.

### E4.4. Turn a path into handles

`AssetLoader::CreateModel(path)` calls `PATHS::ReadFile` and `LoadModelFile`, and creates the mesh, the texture and one
material per submesh. It puts a `ModelAsset` from `core/Model.h` in the `ModelLibrary`: the mesh handle, up to 3
submeshes, and a shared pointer to the skeleton and the clips. It returns the `ModelHandle` that finds it again.
`NullAssetLoader` has an empty library, so a server never opens the file.

- **Chose one call over a call per handle,** because the file already names its texture and its colours.
- **Chose to calculate the shininess and the specular strength from the file's roughness over two constants,** because
  painted (0.82) and team (0.62) differ. The shininess is `2 / roughness⁴ - 2`, which gives 2.4 and 11.5. The specular
  strength is `0.04 * (shininess + 8) / 8`, which gives 0.05 and 0.10. The 0.04 comes from the glTF standard: a surface
  that is not metal reflects 4% of the light. Both formulas ignore the metallic value.
- **Chose Blinn-Phong over PBR,** because the characters are painted and matte. ROADMAP.md's "Materials" has PBR.
- **Chose plain data over an ECS component as the result,** because a component can hold choices about one entity, such as
  `castsShadow`, and the file knows nothing about those. The scene builds the component, as it does for every other mesh.
- **Chose one shared copy of the skeleton and the clips over a copy per World,** because nothing changes them after the
  load, like a mesh.
- The store caches models by path. Scenes load again on each switch, so without the cache each switch would add another
  brute to GPU memory.
- A submesh with no texture throws, because the engine has no glow yet.

### E4.5. Draw one mesh with several materials

`ModelRenderableComponent` holds a `ModelHandle` and `castsShadow`. `DrawModelsSystem` finds the model in the
`ModelLibrary` and adds one `DrawItem` per submesh.
`DrawItem` gets a first index and an index count, and a count of 0 draws the whole mesh.

- **Chose a handle over a copy of the submeshes in each entity,** because every entity with the same model has the same
  submeshes. The component shrinks from 44 bytes to 8.
- **Chose a `ModelLibrary` class over a `GetModel` function on `AssetLoader`,** because the systems in `core` only need to
  look up a model. A test of such a system then needs no fake loader. `AssetStore` owns the library.
- **Chose one component per model over one entity per material,** because main has no parent and child entities, so two
  entities could drift apart.
- **Chose a component of its own over a model in `RenderableComponent`,** because the island's 306 props have no
  submeshes and no clips.
- `castsShadow` is a choice per entity, for a model such as a projectile. Only the first submesh casts a shadow. The
  BLAS holds the whole mesh, so a second one would make each shadow ray test the brute twice.

### E4.6. Put the brute on the island

`TutorialIslandScene` loads the brute and gives it to the player and the dummy. The scene inserts `ModelLibrarySource`, a
resource that points at the `ModelLibrary`. E5 finds the skeleton and the clips there, with the handle the entity already
has.

- **Chose one library for the submeshes and the clips over a separate one for the clips,** because two handles per
  entity could point at different models.
- The player slides without moving its legs until E6 plays the run clip.

### E4.7. Give each entity a team colour

`TeamColours` is a resource with a table of 16 colours. `ModelRenderableComponent` holds a place in that table. The number
goes from the `DrawItem` to the push constant, and `phong.frag` multiplies the surface colour by that entry. The table goes
to the GPU once per frame, at set 0, binding 4. It is only a colour, and says nothing about friend or enemy.

- **Chose a number per entity over a material per colour,** because eight colours on 30 characters would need 240 materials,
  and `kMaxMaterials` is 64. A change of a colour while the game runs would also need new materials.
- **Chose a number over the colour itself,** because the push constant has 16 free bytes and a colour takes 12. Also, one
  change in the table reaches every entity with that number.
- **Chose a field in `ModelRenderableComponent` over a component of its own,** because it is only a tint for the model, and
  a field needs no extra query.
- **Chose a flag in the file over the submesh's name,** because only the converter should know that the material is called
  "team" in Blender.
- Entry 0 is white, so a draw without a team colour changes nothing and the shader needs no `if`.
- The file's own red for the team submesh is not used any more. That submesh's material is white.

**Left out for now**

- The glow of the team colour. The prototype had none, and nobody missed it. The file already holds a red one, as the
  emissive colour, so the glow must follow the team colour once the engine draws it.

## E5. Play idle on screen

**The problem.** Nothing in the engine plays a clip or poses a skeleton. A pose must move the vertices, and the shadow
must follow the skinned mesh.

| task | title |
|---|---|
| E5.1 | Split `RecordCommandBuffer` |
| E5.2 | Turn a clip into joint matrices |
| E5.3 | Move the clip's time |
| E5.4 | Send the joints to the renderer |
| E5.5 | Skin the mesh in a compute shader |
| E5.6 | Make the shadow follow |
| E5.7 | Measure a long run |

The design page plays idle on two brutes, and it can turn off each part. It also holds the build hints:
https://claude.ai/artifact/84itrUmkgLqFVnmzg8esDx

Three choices hold for the whole epic:

- **Chose the clip and its progress on the character, and a pose rebuilt each frame, over bones as entities,** because
  bones as entities cost 12% to 17% more per frame, about 60 times more to spawn, and need the hierarchy that main lacks.
  A game rule that treats many bones as entities would overturn this.
- **Chose a compute shader over the vertex shader,** because the shadow rays need the skinned vertices in a buffer.
- **Chose no tags and no general state machine for clips,** because the game's state already says what a character does.
  E6 adds one system that asks "dead? swinging? walking?" in order, and the first yes picks the clip. A tag cannot say
  which of E6's two layers it means. Transitions that somebody edits without code would overturn this.

### E5.1. Split `RecordCommandBuffer`

`FrameLoop::RecordCommandBuffer` took 160 lines. `RecordImagesForDrawing` now holds the two image barriers, and
`RecordDrawing` holds everything from "begin rendering" to "end rendering". Nothing changes on screen. The compute pass
of E5.5 goes before the BLAS builds, because Vulkan allows no compute work inside `RecordDrawing`.

- **Chose one function for the whole drawing over one that only begins it,** because the begin and the end then sit
  together.

### E5.2. Turn a clip into joint matrices

`SamplePose` and `BuildJointMatrices` are free functions in `core/animation/Pose.h`. They need no World and no GPU.

- **Chose the engine's `Matrix4` over the prototype's 3 rows of 4,** because the math library and GLSL already share that
  layout. The cost is 2,368 bytes per brute over 1,776. Poses that take much longer than the prototype's 0.21 ms for 100
  characters would overturn this.

### E5.3. Move the clip's time

`AnimatorComponent` holds the clip, the progress from 0 to 1, and `loops`. `AdvanceAnimatorsSystem` moves the progress.
`AssetLoader::GetAnimationClip` turns a clip's name into its number once, when the scene loads. The dummy starts at
0.45, so it never matches the player.

- **Chose Update over Fixed,** because the clip only feeds the screen. The prototype used Fixed because the clip decided
  the hits, and then it had to step each clip back in time to draw it. A server runs only Fixed, so it does no animation
  work. A game rule that reads the clip's time would overturn this.
- **Chose a progress from 0 to 1 over seconds,** because E7 copies the attack's progress into it.
- **Chose `loops` on the character over a tag, the file or the clip's name,** because the code that starts a clip knows
  if it loops. The keys cannot say it: attack also ends where it starts.

### E5.4. Send the joints to the renderer

`DrawModelsSystem` builds the pose of each model that has an `AnimatorComponent`, and adds it to a `SkinningList` in the
frame arena. Both draw items of a brute point at the same skin item. A model with no animator keeps its rest pose.

- **Chose one system that poses and draws over two systems,** because two systems need a place on the entity for a number
  that lives one frame. Poses on several CPU threads would overturn this.

### E5.5. Skin the mesh in a compute shader

`CreateModel` uploads the weights. `SkinnedMeshPool` owns the skinned vertex buffers, and gives one to each skin item. A
skin item is one animated instance of a model. `SkinningPass::Fill` copies the matrices and collects the addresses, and
`SkinningPass::Record` adds one dispatch per skin item. `skin.comp` moves one vertex per run. `ComputePipeline` holds any
compute shader that needs only buffers. An image would need a descriptor set, which it does not have.

- **Chose a pool in the renderer over a buffer that the entity owns,** because components have no destructor, so a respawn
  or a scene switch would leak the buffer. Each character borrows a buffer for one frame, because the shader fills it again
  anyway. The pool grows to the most characters drawn at once, at 111 KB of vertices per brute. Far characters that skip
  frames would overturn this, because each one must then keep its own buffer.
- **Chose to skin on every GPU over turning it off without ray query,** because Vulkan 1.3 requires buffer addresses, and
  the engine requires 1.3. `GPUContext` now turns them on for every GPU.
- **Chose buffer addresses in the push constant over descriptor sets,** because each character would need its own set.
- `RecordMeshPass` skips the bind when the mesh handle stays the same. Two brutes share a handle, so it must also compare
  the skin item.
- `RecordMemoryBarrier` sits next to `RecordImageBarrier` in `Barriers.h`, because the BLAS builds need it too.
- The shadow keeps the rest pose until E5.6.
- Nothing times the compute pass yet. E5.7 measures it.

### E5.6. Make the shadow follow

Each buffer in the pool gets its own BLAS, built in the frame's command buffer from the skinned mesh. One small
function picks a build or an update for each structure. It starts with "build when new, update after that".

- **Chose an update over a full build each frame, until E5.7 says otherwise,** because 100 updates took 0.13 ms in the
  prototype. NVIDIA recommends "allow update + prefer fast trace" for main characters. The prototype used "fast build".

### E5.7. Measure a long run

An update keeps the old boxes and stretches them. NVIDIA says the rays slow down when the pose is far from the pose of the
last full build. Idle returns to the same poses, so the guess is that nothing slows down.

Measure in Release with a close camera, for 10 minutes. Compare the time of the mesh pass plus the BLAS work for
three rules: update always, build every N frames, and build always. Compare the "fast trace" and "fast build" flags too.
Keep "update always" when the total stays within 0.1 ms of the best rule.

## E6. Play the other clips

**The problem.** With E5, a character plays one clip on its whole body. It cannot change clips smoothly, or run while its
torso swings.

**Settled**

- Two layers. The legs play one clip, and the torso plays another. The torso is the `spine` joint and
  everything under it.
- The player is already the brute, and it slides. Here its legs start to move.

## E7. Show the attack

**The problem.** The two halves must meet without the attack reading the animation.

**Settled**

- The animation reads the attack's clock, the velocity, the aim and the health.
- The waist twists up to 75 degrees, and it only shows. A hit uses the aim.
- Walking backward plays the run clip in reverse.
- The orientation holds the torso, from E1.2. The demo's `JoinPoses` turns the chest away from the feet, so here the
  hips must turn away from the torso instead.

**Open**

- What a client shows over the network. Nothing sends the clip or the attack's clock today.

## E8. Hold a weapon

**The problem.** A weapon must follow the hand of a moving character.

**Settled**

- The weapon has a component with the character and a joint index, over bones as entities, because only a few
  items follow a joint.

## E9. 2D spatial partitioning

**The problem.** Each attack compares itself with every character, so the cost grows fastest of all the rules.
In the prototype's `CreatureBench`, the worst case took 0.07 ms with 100 characters and 3.3 ms with 1,000.

**Settled**

- It goes inside E3's function, and no caller changes.
- 8 players and a few hundred NPCs do not need it.

## E10. On-hit effects

**The problem.** Nothing on screen shows that a hit landed. The numbers come from the Creature brawl demo, and the
design page adds one effect at a time: https://claude.ai/artifact/SwKkPjkCEzcpwEwEM7zYGC

| task | title |
|---|---|
| E10.1 | Remember the last hit |
| E10.2 | Flash |
| E10.3 | Squash and lean |
| E10.4 | Small camera shake when you get hit |
| E10.5 | Freeze the poses |

The damage code writes the hit once, and every effect only reads it. No effect moves a character or changes the
fight, so the server runs none of them.

### E10.1. Remember the last hit

`HitReactionComponent` holds the step when the effects started and the direction of that hit. E3's damage system
writes it.

- **Chose a component that every character always has over one added on each hit,** because the command buffer adds a
  component only at the end of the phase. In `prototype/game`, a second hit in the same frame did not see the first
  one.
- A hit within 20 steps of the last start deals its damage but starts no effects. A crowd then causes at most 3
  flashes a second. The 20 is a guess, so tune it in a real fight.

### E10.2. Flash

The body turns lighter and fades in 0.14 s. A value `v` falls from 1 to 0, and the shader adds `0.19 * v * v` of white
to the final colour. The amount goes from `DrawItem` to the push constant, and `phong.vert` hands it to `phong.frag`.

- **Chose a value per draw over a second material,** because a material swap cannot fade, black texels stay black, and
  each texture needs its own white material. The animation prototype swapped materials.
- The push constant uses 116 of the 128 bytes that Vulkan guarantees, so 4 more fit. `DrawItem` grows from 84 bytes,
  and its `static_assert` and the frame arena depend on that size.
- Vakarian picked 0.19 on the design page, which has no tone mapping, like the engine. The lights there are not the
  island's lights.

### E10.3. Squash and lean

The body gets 10% shorter and 10% wider, with the same `v` as the flash. It also leans about 5 degrees away from the
attacker and comes back in 0.18 s. Both change only the drawn matrix, so the shadow follows.

- **Chose the squash over the prototype's 18% growth on every axis,** because it reads as an impact.

### E10.4. Small camera shake when you get hit

`FollowCameraSystem` adds a random offset after its smoothing. It starts at about 6 cm and ends after 0.09 s. The 6 cm
is an estimate that matches the demo at the engine's camera distance.

- **Chose only the player who got hit over every hit nearby,** because the shake moves the whole view while you aim.

### E10.5. Freeze the poses

The attacker and the victim hold their pose for 3 steps. Then the pose plays at 1.5 speed for 6 steps and catches up.

- **Chose the pose over the attack's clock,** because a stopped clock would delay swings in a fight with 8 players, and
  the server would have to run it. The demo stops the clock.
- The attacker needs to know that its swing landed. E3 must store that next to the attack's clock.

**Open**

- How a client learns about a hit. The snapshot carries only the transform and the kind. Proposed: the start step goes
  in the snapshot, because the next snapshot repeats it when one gets lost.

**Left out for now**

- A shove, because it may break the balance of the fight. It would also need the server.
- A star flash and sparks, because the engine has no particles.
- Critical hits.

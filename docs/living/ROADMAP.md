# Roadmap

**Last updated:** 2026-12-30.

## Contents

- [ECS](#ecs)
  - [Hardening](#hardening)
  - [Relationships](#relationships)
  - [Change ticks](#change-ticks)
  - [Worth weighing](#worth-weighing)
  - [Concurrency](#concurrency)
- [Physics](#physics)
  - [Collision](#collision)
  - [Rigid bodies](#rigid-bodies)
  - [Fixed step additions](#fixed-step-additions)
- [Math](#math)
  - [Owning the math library](#owning-the-math-library)
- [Rendering](#rendering)
  - [Frustum culling and transforms](#frustum-culling-and-transforms)
  - [Basic shapes](#basic-shapes)
  - [Model import settings](#model-import-settings)
  - [Model optimizations](#model-optimizations)
  - [Other textures for a model](#other-textures-for-a-model)
  - [Materials](#materials)
  - [Many trees and props](#many-trees-and-props)
  - [After ray query shadows](#after-ray-query-shadows)
  - [After the skybox](#after-the-skybox)
  - [ImGui debug UI](#imgui-debug-ui)
  - [Game UI](#game-ui)
- [Debug tools](#debug-tools)
  - [Persistent debug lines](#persistent-debug-lines)
  - [A shipping build](#a-shipping-build)
  - [Automated game tests](#automated-game-tests)
- [Networking](#networking)
  - [After the Boss Fight Scene](#after-the-boss-fight-scene)
- [Input](#input)
- [Audio](#audio)
- [Platform](#platform)
- [Miscellaneous](#miscellaneous)

## ECS

### Hardening

Step 3 measured `Playback` on 2026-10-26: about 0.6 microseconds per frame in Scene0, down from about
0.7, so it did not grow and this block did not need to come first. None of it blocks other work: the
physics scenes hold a few hundred entities, created once.

| # | builds | why |
|---|---|---|
| 6 | Run conditions: `Add` takes an optional function that reads world data and answers run or skip. `RunPhase` asks it before each run. The C and M toggles become a `DebugView { showWires, showMeshes }` in the World's `Resources` (dev-notes/resources.md), written by an ordinary system in Update | Step 4a switches systems with a flag on `System` that only `SystemRegistry::SetEnabled` flips. That works for two toggles, but the on/off state hides in the registry. As data in the world, it can be printed, saved and shown like any component, and one condition (a `GamePaused`, say) can gate many systems at once. Bevy's `run_if` and Unity's `RequireForUpdate` work this way. The flag's `continue` in `RunPhase` stays; only the question changes. The store's mask can answer "are all of this system's resources there" with one AND. First user: the pause menu (Game UI row 4), with one `GamePaused` condition in place of the scene switching the game's systems off |
| 8 | Stable type identity: identify a type by a hash of its compile-time name, keep the dense id for runtime, and register in the exe only | `IdOf<T>` is a header static, so each DLL gets its own counter, and the same mask means different things across the boundary. Needed by the first save. Networking row 7 gives the wire its own ids, and no row plans DLLs |
| 9 | Faster migrations: a column lookup table per archetype (`FindColumn` becomes an array read), walking only the shared bits of the two masks in `MoveEntity`, and an archetype edge cache (the archetype reached by adding component X) | Only when the counters show migration cost. Measured 2026-09-30 with `EcsBench`: 0.114 to 0.124 microseconds per migration from 1,000 to 100,000 entities, and 24,000 migrations fit in a 4.2 ms frame. Missing 60 fps would take about 130,000 migrations in one frame (dev-notes/profiling.md) |
| 10 | Enableable components: one bit per entity per component, toggled with no structural change, honoured by queries | The answer if archetype churn ever dominates. Adding a tag is a full row copy here, against a push into one pool in EnTT. The counters say when |
| 11 | Writes to other entities sorted by target first | A damage system that reads a contact and writes `Health` on another entity chases a pointer per write. Sorting the events by target is the usual answer. Only once it shows in a profile |
| 13 | A chunk size per archetype, overriding the World's `chunkBytes` | Only once the 4, 16 and 64 KB benchmark (dev-notes/ecs-chunks.md) shows that different archetypes want different sizes: a wide row fits few entities in a small chunk, and a tiny row wastes a large one. Unreal Mass has this as `ChunkMemorySize` in `FMassArchetypeCreationParams`, where 0 means the default |
| 15 | Declared resource access: a `System` lists the resources it reads and writes, as it lists components, and `SystemContext` gains a read-only `Get` | Today any system can call `Get<T>()` and change any resource, the input and the camera included. On one thread that is harmless. Once systems run in parallel, the scheduler must know who writes what, or two threads write one resource at once. Bevy splits `Res` from `ResMut` for this. Comes with the threading work |
| 16 | A wider `ComponentMask`: a small bitset type of four `uint64_t` (256 bits) with `Set`, `Test`, `&`, `\|` and an any-bit check, sized by `kMaxComponents` alone. The five places that shift `ComponentMask{1} << id` call `Test` instead. `ResourceMask` has the same 64 limit and could take the same type | The mask holds 64 component types. Main has 33, the UI prototypes took the count to 51 (prototype 3, 2026-12-16), and inventory, crafting and AI would pass 64. Only the mask caps it: the archetype key (`KeyId`) already holds a 31-bit id. Four words over two, so the wall moves once and the width stays one constant. The speed cost is close to nothing: queries cache their matches and rebuild only when a new archetype appears, and the per-frame users test one bit. Bevy 0.20 stores access in growable `FixedBitSet`s, because its types can register at run time; ours are known when the engine compiles. Bevy also keeps an index from each component to the archetypes that hold it, so a query checks only the archetypes of its rarest component. That is a separate step, worth it once archetypes multiply. Overturn: a profile that shows query matching or the system conflict check in the hot path |

**Row 9, a further option: power-of-two rows per chunk.** Round `rowsPerChunk` down with
`std::bit_floor`, and the row-to-chunk lookup becomes `row >> rowShift` and `row & rowMask` instead of a
divide. The cost is chunk space: a row that fits 300 times gets 256, and one that fits 511 times wastes
about half the chunk. The lookup runs only in `GetComponent` and migrations, never in the chunk loops,
so it comes with row 9's trigger: the counters show migration cost.

**Row 10, the alternative: sparse-set storage.** Bevy lets a component opt out of the archetype tables
and live in a sparse set. Adding and removing it then moves nothing, but iterating it gets slower. Bevy
suggests it for per-frame markers and short status effects; here that means `PickedComponent`, `DynamicBodyTag` and
`DebugWatch`. Same trigger as row 10: the counters show archetype churn. Weigh both when it fires.

**Row 8 and networking.** A packet needs stable type ids only if it carries component ids. The
networking scene sends snapshots in a fixed, hand-written layout (network ID, position,
orientation), so row 8 can wait for saves.

Rows 1, 2, 4, 7 and 12 were built by the ECS hardening plan that ended on 2026-11-05, and row 5 by
the resources plan that ended on 2026-11-19 (dev-notes/README.md, "Plan steps"); the numbers of the rows left keep their
old values, so references to them still hold.

### Relationships

From the relationships prototype (prototype 2, 2026-12-14) and the UI-on-entities prototype
(prototype 3, 2026-12-16). Both built these in worktrees, and main has none of them. Each row holds
a feature with a user: a part with no user of its own sits inside the row that needs it.

| # | builds | why |
|---|---|---|
| 1 | The `parent+depth` hierarchy, with the hooks and the archetype key it needs. **Hierarchy:** a non-fragmenting `ParentComponent` (8 bytes), ordered child lists inside the World (`ChildLists`), a `(ParentDepthTag, n)` pair, a destroy that takes the whole subtree, and depth-ordered queries (Flecs' `cascade`), sorted when the match list rebuilds. The command buffer records `CreateChild(parent, components...)`, which reads the parent's depth at playback, and `AddPair` and `RemovePair`. **Hooks:** `OnAdd`, `OnRemove` and `OnReplace` per component type per World, run inside the structural calls, so systems see them at command buffer playback. They keep each parent's child list right when a child is added or destroyed. **Key:** the archetype key becomes a sorted list of 64-bit IDs (`KeyId`), where an ID is a component or a pair `(relation, target)`. A hash map finds archetypes. Each archetype keeps a mask built from its key, so queries still match by mask, and a query on a relation matches every target. `World::AddPair`, `RemovePair`, `HasPair` and `ChangeKeyIds` change pairs | It has the fastest pass for many NPCs with a few parts each, memory within 14% of the smallest design in every scene, and the child order that UI needs. It is the design Flecs ships. Opening an 11-node menu through the command buffer costs about 2 µs. Users: Game UI row 4 and Rendering, Frustum culling row 2. Rejected: a fragmenting `ChildOf` pair (one archetype per parent: 49 MB for 1,000 NPCs, and the archetype limit near 22,000 NPCs) and a linked list in the rows (36 more bytes per entity, up to 7 writes per reparent). Overturn: a scene that reparents deep subtrees every frame, at about 270 ns per moved node. **The key** exists for the depth pair: the mask cannot hold a value, the key can. It costs about 20 ns more per create in a World with few archetypes, because the create sorts and hashes the IDs. Loops pay nothing. If spawn cost ever shows, a cache from the last key to its archetype, or Flecs' add edges (Hardening row 9), removes the sort and the hash. **Hooks** cost one AND per structural change when the type has no hook. They are not Worth weighing row 1, which is about constructors and destructors. Scanning stays the default way to react to data (ECS.md rule 7). A hook fits a value that changes rarely and has few readers, such as a boss health bar, and only when its writer goes through `AddComponent`. Prototype 3 measured a hook at 2.1 times a scan's cost when every enemy takes damage every step |
| 2 | O(1) child removal: store each child's place in its parent's list (4 bytes per child, and every shift patches the moved children), or remove runs of neighbours in one shift, as Flecs does | Removing one child from a parent's list shifts the rest. At 10,000 items in one container a removal costs 2.1 µs, so a frame that removes 100 items pays 0.21 ms. Build it before loot containers grow to thousands of items. Measure both fixes in the real build |

### Change ticks

Prototype 3 (UI on entities, 2026-12-16) built this in a worktree. Main has none of it. It has its
own heading because it has nothing to do with parents and children.

| # | builds | why |
|---|---|---|
| 1 | Per-column change ticks, as Bevy 0.20's `summary_tick`: every row add, row remove and mutable access stamps the column. `Read` and `ReadComponent` read without stamping. `SetIfChanged` and `SetComponentIfChanged` stamp only on a real change. `Query::ChangedSince(mask, tick)` answers whether any matched column changed. Built with Game UI row 4, its only reader | A system can skip its work when nothing it reads changed: an idle menu costs almost nothing, and the UI draw copies cached quads. Game UI row 4 is the only reader so far. Structural changes cost the same as without ticks, within run-to-run spread (prototype 3, `HierarchyBench [Plain]`). The ticks need a discipline: read with `Read`, write with `SetIfChanged`, or a reader sees a change every frame. A mover still dirties its whole column every step, so this does not help the transform build (Rendering, Frustum culling row 1's rejected options) |

### Worth weighing

Not planned, and maybe never needed. Each row records a trade and the sign that would make it worth
building. Until that sign shows, the row only reminds.

| # | builds | why |
|---|---|---|
| 1 | Lifecycle hooks: a ctor, dtor and move function per component type, stored by `Register<T>()` and called by migrations, swap-remove, `Clear`, chunk returns and new rows. Trivially copyable types keep the `memcpy` path | Rule 4 keeps every component plain bytes, so no component can own a socket, a vector or a map. Flecs lifts that limit with hooks, and Bevy 0.19 then stores resources as components on entities. The command buffer is the expensive part: it stores components as raw bytes and must move values in and out instead. The risk is what hooks allow: a vector in a hot component keeps its elements off the chunk, and iteration loses its cache benefit. Rule 4 forbids that today; with hooks, only discipline does. The sign: an observer, a hook, an entity inspector or saving starts needing its own version for resources, which live in a separate store, `Resources` (dev-notes/resources.md) |
| 2 | Templates for entity trees: a tree of entities tagged `Prefab` that queries skip, an `IsA` link from each instance, and a tree spawner that caches the archetypes the children go into. One system for UI screens and scene trees, such as an NPC with its weapon. Instances copy every component at spawn; nothing is shared (cut 2026-12-16) | Prototype 4, postponed on 2026-12-16 so the UI work starts in main (docs/findings/2026-12-ui-prototypes-brief.md). Until then, each screen's build code is one function that takes a parent and returns the ids of the nodes it made, a template in code as in Bevy's BSN. A spawner calls the same create paths (`CreateChild`, the screen tags), so adding templates later costs a new spawner, not a rewrite. The sign: the UI holds many copies of one tree (40 inventory slots, a player list) and the spawn code grows long and repetitive. Open then: whether `IsA` is a pair or a plain component, how code finds a node in a new instance, how a spawn sets per-instance values, whether one Instantiate command in the command buffer replaces the per-node records, and how the server sends a template id plus changed values. Read Flecs' `IsA` and `src/addons/prefab/tree_spawner.c` first |

### Concurrency

| # | builds | why |
|---|---|---|
| 1 | Systems split across threads | Effort medium (a guess from 2026-09-27). Barely changes the ECS: one command buffer per thread, merged at the sync point |

Systems and phases' design lists what threads need beyond the command buffers: a reader-and-writer
check, `Conflicts(a, b)`, next to `Print`'s shared-writes note; one command buffer per thread, merged
in a fixed order; a thread pool; and declared reads and writes for shared data that is not a
component, such as the `DrawList`. A render thread would also need one frame arena per frame in
flight. A guess, not measured: if the three habits in ECS.md's "Systems and phases" hold, this is
one class of a few hundred lines plus one line per system, and no system body changes.

## Physics

### Collision

Shapes in `PhysicsScene` pass through each other and through the floor, and nothing stops a released
shape from falling forever: F3 restarts the scene instead. Step 4 left collision out of scope.

| # | builds | why |
|---|---|---|
| 1 | Shape-against-shape collision: detect contacts between the four colliders, then resolve them | The colliders and their ray tests exist since 4b, and the constraint solver since 4c, so a contact can become one more constraint in Fixed |
| 2 | A floor | The cheapest first contact, and it ends the endless fall |

### Rigid bodies

From the non-uniform scale bonus, 2026-11-14 (dev-notes/non-uniform-scale.md).

| # | builds | why |
|---|---|---|
| 1 | Build the mass properties from the `TransformComponent`, so the scale is written once | Each body states its scale twice, in the `TransformComponent` and in the `InertiaTensor` call, and nothing keeps them equal. Stretching a sphere's `TransformComponent` alone made it spin like the old round sphere, and the uniform-scale assert never saw the stretch. A tensor that differs from the shape on purpose, for feel, would be set by hand afterwards |

### Fixed step additions

From step 3's design of `FixedStep`. Each comes when something needs it.

| # | builds | why |
|---|---|---|
| 1 | Pause and single step: freeze physics and advance one step per key press | For debugging physics frame by frame |
| 3 | A time scale, for slow motion | If it must also slow Update, pause and time scale may need a third class between `Timer` and `FixedStep`, as Bevy's `Time<Virtual>` |
| 4 | The step size as a setting | If constraints need 120 Hz |

Glenn Fiedler's "Fix Your Timestep!" is the standard write-up.

## Math

### Owning the math library

Decided 2026-10-28: Humber's math library is ours now. It has been edited many times (`kPi`, the
trivially copyable types, `kVerySmall`), and 4b deleted parts of it. Row 5, the macros turned into
constants, is done (`kVerySmall` and `kVeryCloseToOne`, checked 2026-12-16).

| # | builds | why |
|---|---|---|
| 1 | Move it out of `external/` into the engine's own folders | The folder still says "someone else's code". A namespace should match its folder |
| 2 | Restructure it, and drop what nothing uses | The `MATHEX` dual quaternion and 2D sets may be unused. Check before deleting |
| 3 | Move general math into `MATH`: `PHYSICS::SolveQuadratic`, and maybe `PHYSICS::Ray` | They are not physics. Until the move they stay in `PHYSICS`, so each name matches its folder |
| 4 | Add license files for `external/MathLibrary` and `external/glm` | Neither came with one. Needed before the repository goes public |

## Rendering

### Frustum culling and transforms

Rows 1 to 3 need culling (row 4), or the ECS hardening above, before they pay off. The camera already
reaches systems: it is a resource, read with `context.Get<Camera>()`.

| # | builds | why |
|---|---|---|
| 1 | `StaticMatrix`, a matrix component built once at load. Holding it means the entity never moves, so the TRS build skips it with the query's `none` mask and the draw system reads it straight | Culling is its second reader. To weigh: a 64-byte matrix in the same archetype as gameplay data halves the rows per block, which raises the copy cost of every structural change. Unity stores `LocalToWorld` and Bevy `GlobalTransform`, both derived, both written by one system, both documented as stale for part of the frame. Cache only what never moves: a mover pays the build either way, and 4,001 of them cost 0.124 ms |
| 2 | Parent and child transforms, on the `parent+depth` hierarchy (ECS, Relationships row 1): a depth-ordered query builds each parent's world matrix before its children's. A child reads its parent's world matrix, so every parent stores one: a world-matrix component rebuilt every step, as Bevy's `GlobalTransform` | Scene3's turrets copy their parent's transform by hand. Parents must update before children, and archetypes group by which components an entity has, not by a value such as depth (house rule 10). Prototype 2 (2026-12-14) settled how: depth is a `(ParentDepthTag, n)` pair in the archetype key, so it is part of archetype identity as in DOTS, and the query walks shallow archetypes first. Needs the hierarchy, not row 1: `StaticMatrix` is for things that never move, and a weapon on a walking NPC moves every step |
| 3 | Shared fragments, and one instanced draw per archetype | Scene3 drew 2,944 items one draw at a time. A survival map holds many trees and rocks of one mesh, so the instanced draw matters for the game. "Many trees and props" has the measured cost. It sits next to "After ray query shadows" row 2, the GPU scene buffer: weigh the two together. The shared fragments are the component sharing cut from templates on 2026-12-16 (ECS, Worth weighing row 2) |
| 4 | Frustum culling | Effort medium (a guess from 2026-09-27). Does not change the ECS: it is a system |

Rejected 2026-10-26 for row 1, after reading how Unity, Bevy and Legion do this. **A per-frame dirty
tag:** adding and removing a component is a structural change at about 8 migrations per entity, so
marking 4,000 movers would cost thousands of migrations a frame to save 0.124 ms. No shipping ECS
marks dirtiness by adding a component. **A write version per column:** nearly free to track, but an
archetype holds every row in one run, so one drifting rock dirties all 4,000 beside it. Prototype 3
built this as change ticks (ECS, Change ticks row 1), and the answer held: a mover marks its whole
column every step, so the ticks do not help the transform build.

A camera **entity** is not planned. The trigger for it is the engine having to loop over cameras:
split screen, a shadow or minimap view, a camera rendering to a texture. One view is a field; several
views are a column. A Warcraft III-style minimap draws unit dots and the map in 2D, so it is not a
second view and does not fire this trigger. Unity keeps the camera out of the ECS for this reason, and Bevy puts `Camera`,
`Frustum` and `VisibleEntities` on one entity so that N views are N entities. Follow cameras, shake
and splines do not need it, and `FlyCameraController` already shows that.

### Basic shapes

From physics step 4a's design, 2026-10-27. Generated meshes for the basic shapes, beside the existing
`CreateCube()`. Wanted for level blockouts,
placeholders, prototypes and test scenes; all three prototype games were built from cubes. Not needed
for step 4: the physics scene reuses Mario and the cube.

| # | builds | why |
|---|---|---|
| 1 | `CreateSphere()`, `CreateCylinder()` and `CreateCapsule(radius, halfHeight)` on `AssetLoader`, generated in code. The sphere and the cylinder are unit meshes; the capsule is cached per size | `TransformComponent.scale` is a `Vec3` since the non-uniform scale work, so a unit cube scaled to 2 x 1 x 4 is already the box, and a unit cylinder takes any radius and height the same way. A capsule cannot: scaling it stretches its round caps, so it is generated at the collider's sizes. The sizes follow the collider convention, half sizes measured from the centre. Godot builds its primitives this way (`CapsuleMesh` has `radius`, `height`, `radial_segments`, `rings`); Unity's `CreatePrimitive` uses fixed built-in meshes |

**Decided against: a spawn helper** that creates the mesh, the entity and the matching collider in one
call, as Unity's `CreatePrimitive` does. Creating a mesh and creating a collider are separate actions:
the mesh is a shared asset in `AssetStore`, and the collider is a component on one entity. Nothing
links them except the same numbers passed to both. Keeping the two calls visible in scene code keeps
that clear.

### Model import settings

From physics step 4a's design, 2026-10-27. A collider is centred on the entity's origin and sized by
`TransformComponent.scale`, so a model in the wrong units or with its origin off centre puts the collider in
the wrong place, or makes every collider number read in odd units. Not needed while the physics scenes
use centred unit meshes.

| # | builds | why |
|---|---|---|
| 1 | Import settings passed with the load, such as `CreateMesh("Mario.obj", {.fitSize = 1.0f, .recentre = true})`, and part of `AssetStore`'s cache key | The store caches meshes by path and shares them between scenes, so a separate `AdjustMesh` call after the load would change the mesh for every scene and miss the copy already on the GPU. With the settings in the key, the same file with and without them becomes two meshes |
| 2 | An import scale: a known unit factor per file (centimetres to metres is 0.01), or fit to a size from the bounding box | Keeps `TransformComponent.scale = (1, 1, 1)` meaning "the size the model is meant to be", so collider numbers are plain metres and scale stays free for gameplay. A uniform scale cannot deform the mesh: positions are multiplied by one number, and normals, UVs and indices do not change |
| 3 | Recentre: subtract the bounding box centre from every vertex | The engine can measure where the origin sits but cannot know whether it was meant: a character's origin at the feet lets it stand at y = 0, and a door's sits on its hinge. So recentring is a choice made per model, never automatic. Where the origin is meant, the alternative is an offset on the collider, which Unity's colliders have as `center` and step 4a left out |
| 4 | The facing fix: turn a model that faces -Z to +Z at load | Every character's front is +Z. `puckbot_full.obj` faced -Z, and a script had to turn the file by 180 degrees |

### Model optimizations

From E4's design talk, 2026-12-30. Characters already load from a binary file, `.vknmodel`. The sizes come from a throwaway
script that read the 24 files in `assets/meshes/` and the brute, `wolf_lizard_06_brute.vknmodel`. Nobody has measured how
long a load takes, so print the load time of each file before starting a row.

| # | builds | why |
|---|---|---|
| 1 | BC7 for the textures of models. The converter writes them, and the GPU reads them directly | A 2048 texture drops from 16.8 MB to 4.2 MB on the GPU. For all 30 characters, that is 503 MB down to 126 MB (arithmetic, without mipmaps). It also skips decoding the JPEG. Start when many characters load at once. The PNG in the art handoff is the better source than the JPEG in the GLB. "After the skybox", row 2 does the same for the skies |
| 2 | A joint that stands still in a clip stores one key | The brute's clips drop from 744 KB to 343 KB with no loss. In its 14 clips, 499 of the 518 position tracks and 137 of the 518 rotation tracks never change. A small change to the converter and the loader, and it needs a new format version |
| 3 | Rotations with 16 bits per number | With row 2, the brute's clips drop to about 181 KB, with a small loss of precision. Only with hundreds of clips |
| 4 | OBJ meshes converted to a binary file | The 24 OBJ files hold 88 MB of text, and 24 MB as raw vertices and indices. The engine also stops parsing text and searching for equal vertices at each start. Two statues, `athena.obj` and `eirene.obj`, make up 84 of the 88 MB, so the tutorial island gains little. Start when a measured load is too slow |
| 5 | Loading on another thread | The game keeps drawing while the files load. Start when a scene switch freezes for too long |
| 6 | Freeing the textures that the next scene does not use | `AssetStore` loads a texture when a scene asks for it, and keeps it until the game closes. A 2048 texture takes 16.8 MB on the GPU, so ten characters from old scenes hold 168 MB. A handle is a position in `textureList`, so a freed place must stay empty or get reused safely, and the materials that point at the texture must go first. Start when the textures of all visited scenes no longer fit in GPU memory. Row 1 pushes that point back |

### Other textures for a model

From the model viewer's texture talk, 2026-12-30. One model can wear another texture, such as a greyish green brute. The
file name links them: `<model>.<name>.jpg` or `.png` next to the `.vknmodel`. The model viewer already shows them, and
`wolf_lizard_06_brute.grey_green.jpg` is the test texture.

| # | builds | why |
|---|---|---|
| 1 | `CreateModel(path, texture)`, where the texture name is optional | Two brutes with different textures share one mesh, one skeleton and one set of clips. Only the texture and the materials are new. The engine loads the second texture only when a scene names it. Each texture needs its own material per submesh, and `kMaxMaterials` is 64. Team colours need no material. Needs E4 |

### Materials

From E4's design talk, 2026-12-30. The shader uses Blinn-Phong, and `CreateModel` calculates its two values from the
roughness in the `.vknmodel`.

| # | builds | why |
|---|---|---|
| 1 | PBR (physically based rendering): `phong.frag` reads the roughness and the metallic value directly, in place of a shininess and a specular strength | Low priority. The characters are painted and matte: all 30 use roughness 0.82 and 0.62, and the highest metallic value is 0.05, so the RTS camera would show little difference (a guess, nobody compared them). It changes the look of every scene, and the 20 materials that the scenes create need new numbers. The `.vknmodel` already holds both values. Start when a model needs real metal or a shiny surface |

### Many trees and props

From E4's design talk, measured 2026-12-31 on the tutorial island. Release, 1280 × 720, RTX 4060 Laptop, one or two runs
per number. The second column has 10 copies of each prop, close together, so its props overlap more than a real forest.

| | 306 props | 3,060 props |
|---|---|---|
| CPU, the draw loop | 0.05 ms | 0.36 ms |
| GPU, the mesh pass | 1.00 ms | 4.59 ms |
| GPU, nearest props first | 0.84 ms | 3.18 ms |
| GPU, no shadows | 0.08 ms | 0.28 ms |

The shadow rays take about 92% of the mesh pass. Each pixel sends up to one ray per light, also when a nearer leaf covers
that pixel later.

**The screen size matters as much as the props.** 2560 × 1440 has 4 times the pixels of this test, and the mesh pass takes
3.77 ms there with today's 306 props. The savings in rows 1, 2 and 6 were measured at 1440p in the shadow cost prototype
(`docs/findings/2026-12-shadow-cost-prototype.md`, which stays local). Rows 1 and 2 together, with the ground and the
lagoon casting no shadow, bring it to 0.89 ms. Measure at 1440p before and after each row.

| # | builds | why |
|---|---|---|
| 1 | A depth pass before the mesh pass. It draws every solid object with no colour and no shadow rays, and then the mesh pass shades only the nearest surface of each pixel | No hidden pixel sends a shadow ray. It saves 41% with 306 props, 68% with 3,060, and 43% at night with 6 lamps. Drawing the nearest props first saves only 17% with 306 props. The cost is a second draw per item, and the savings above already include it. Both vertex shaders need `invariant gl_Position`, or the equal depth test can fail. With shadows off, it may cost more than it saves (not measured) |
| 2 | A light that casts no shadow | The island's fill light sends a ray per pixel too, and its shadows are faint. One flag per light removes those rays, and that saves 53%. The picture changes in 6% of the pixels, and the change is hard to see. Objects already have this switch: turning it off for the ground and the lagoon saves another 12%, because every ray starts inside the ground's box |
| 3 | Instanced draws for the props: "Frustum culling and transforms", row 3 | One draw per mesh in place of one per prop, so 12 draws for the island's 306 props. It saves CPU time only: the GPU still shades the same pixels. Start when the draw loop takes a real share of the frame, at some thousands of props |
| 4 | A cached shadow map for what never moves. The engine draws the shadows of the trees and the props once, from the sun, and each frame only reads the map. Rays, or a second small map, cover the characters | The trees and the sun stand still, so today's rays find the same answer every frame. A pixel then pays a texture read, and that cost barely grows with the number of trees. The price is a second shadow system, and softer or blockier edges than the rays give. A light that moves, such as a day and night cycle, makes the engine draw the map again. "After ray query shadows", row 1 needs shadow maps too, so build the two together. Start when rows 1 and 2 are in and 1440p is still too slow |
| 5 | A directional light: a light with a direction and no position. Its rays are parallel and it is equally bright everywhere | The tutorial island fakes its sun and its fill light with point lights placed far away. The fill light sits only about 110 m away, so the near corner of the island gets about 2.8 times the fill light of the far corner (arithmetic, not measured). Each colour also needs a huge intensity to survive the distance, 117,249 for the sun. This row saves no shadow rays: row 2 does that, and both change `Light` and `phong.frag`, so build them together. A shadow ray needs a fixed length here, because there is no light position to stop at |
| 6 | Shadow rays only for the brightest 4 lights at each pixel. The other lights still add their light, with no shadow check | Many lights at night. It saves nothing with 6 lamps, 24% with 10 lamps that reach 18 m, and 46% with 32 torches in one camp, because it helps only where more than 4 lights reach one pixel. Few lights with a short reach avoid the problem. Not tested in motion: a shadow may pop when two lights swap places. Start when a real level has many lights that overlap |

Rejected 2026-12-31: **sorting the draw list by material and mesh.** The island needs 3 material binds and 149 mesh binds
in today's order. The sort changed neither the CPU time nor the GPU time beyond the noise between two runs. An instanced
draw groups the props anyway.

### After ray query shadows

From the ray query shadow design talk, 2026-11-11, and what its plan found (ended 2026-11-14,
dev-notes/ray-query-shadows.md). The plan kept a seam open for rows 1 to 3: `shadowFactor` in the
shader, the TLAS split into fill and build, and one source of transforms in the `DrawList`. "Step N"
means a step of that plan.

| # | builds | why |
|---|---|---|
| 1 | Shadow maps as a second body for `shadowFactor`, picked by the shadows switch (Ctrl+K) | Ray query needs a GPU with ray tracing support, so players on older cards get no shadows without a fallback: about 16% or more of Steam players in October 2026. Shadow maps are not always faster: they pay a depth pass per light, ray query pays per pixel per light (0.26 ms in Scene1 with its floor), so the GPU timers decide. "Many trees and props", row 4 uses the same maps for the trees |
| 2 | A GPU scene buffer: one storage buffer with every object's transform and material index, written only where an object changed, read by index in the shaders | Today each `DrawItem` costs one push constant and one draw, and the CPU sends every transform every frame. The buffer allows one draw for many objects and GPU culling, and lets raster, the TLAS and compute read one copy. Only once `Scene0` shows draw call cost. Rendering row 3 of "Frustum culling and transforms" (instanced draws) is a neighbour |
| 3 | A compute shader that fills the TLAS instances from the GPU scene buffer | Moves the per-frame instance loop off the CPU, so transforms never travel back through it. The TLAS build reads only the instance buffer, so it does not change. Needs row 2: without it, the CPU uploads the transforms anyway. No source confirmed this as common practice; Unreal has a flag for a GPU copy of instance transforms |
| 4 | Batched BLAS builds with compaction: every mesh's build in one command buffer with one shared scratch buffer, then a compacted copy of each BLAS | Step 4 builds one BLAS per mesh with its own submit, wait and scratch buffer. Batching waits once and shares the scratch, which NVIDIA's tutorial does mainly to stay inside a memory budget. Compaction copies each built BLAS into a smaller buffer; NVIDIA claims 20 to 50% savings without measurements, and it fits a batch: build, query the compacted sizes, copy. With a handful of cached meshes neither shows (a guess, not measured). Start when load time rises with mesh count, when streaming arrives, or when BLAS memory becomes a concern |
| 5 | A fix for the shadow terminator: the jagged self-shadow where a low-poly surface turns from the light | Seen on Mario's boots, cap brim and gloves. A bigger ray offset hides it but thins every shadow, which costs small objects most, so the offset stayed 0.01 (step 7). The targeted fixes: Ray Tracing Gems II, chapter 4 ("Hacking the Shadow Terminator", Hanika), and Disney's "Taming the Shadow Terminator"; neither was read in full |
| 7 | TLAS update mode instead of a full rebuild | Step 5, decision b chose a rebuild every frame with `PREFER_FAST_BUILD`, and named update mode as the next move once the build zone shows a real cost. It reads 0.120 ms for 1,000 instances. An update needs the same instance count as the last build, so scene changes still rebuild |
| 8 | Soft shadows: a light with a radius, several rays to random points on it, and a denoiser or frame accumulation | One ray to a point light gives only 0 or 1, so edges are hard. The Khronos tutorial calls soft shadows "native" to ray query because no new technique is needed, but the rays multiply and few rays are noisy. Shadow maps soften with PCF or PCSS instead |
| 9 | A switch that forces ray query and timestamps off on a GPU that has them | Every ray query and timestamp branch has a path for GPUs without them (no binding 2, no second pipeline, no GPU times), and no run has taken it: both GPUs on this machine support both. Since the skybox, set 0 without ray query is bindings 0, 1 and 3, a gap in the binding numbers that no run has built |

### After the skybox

From what the skybox plan found (ended 2026-11-17, dev-notes/skybox.md). "Step N" means a step of
that plan. The target game's high top-down camera barely shows the sky, so rows 2 and 3 wait for a
scene that does.

| # | builds | why |
|---|---|---|
| 1 | Mipmaps for `Texture` and `CubeMap`: a level chain built with `vkCmdBlitImage` after the upload, one chain per cube face, and `maxLod` raised to match | Both create `mipLevels = 1`, and their samplers set `maxLod = 0`. When a texel is smaller than a pixel, the GPU picks one texel and skips its neighbours, so fine detail shimmers as the camera turns. For the top-down game the ground matters more than the sky: a steep view of a ground texture is where shimmer shows most. Vakarian found the skies low quality; the faces are 2048, about one texel per screen pixel, so missing mipmaps are the likeliest cause, not the size (a guess, not measured). Anisotropy is on but does little without levels |
| 2 | Compressed sky faces: BC7 for colour skies, or BC6H for HDR ones, converted when a sky is added | Each 2048 sky takes 6 × 16 MB = 96 MB as `R8G8B8A8_SRGB`, and Scene1 loads three (arithmetic, not a measurement). BC7 holds a texel in 1 byte, a quarter of that. BC6H also removes the banding of 8-bit gradients, such as the sunset haze |
| 3 | The sky facing check by script: `run-game.ps1` turns the camera along +X, -X, +Z, -Z, up and down over the marked test sky, and takes a screenshot each time | Step 6, decision b planned it, and it never ran: Vakarian checked the facing by eye. A swapped face or a sign change in `skybox.frag` would then show without anyone looking. `assets/skyboxes/test/` already holds the marked faces |
| 4 | Sky source sheets and the test sky out of `assets/` | CMake copies everything under `assets/` next to the executable on each build. `night/` and `red_skies/` each still hold their 6144 × 4096 source sheet, `sky1.png`, which nothing loads, and `test/` loads nowhere in the game |

### ImGui debug UI

| # | builds | why |
|---|---|---|
| 1 | Dear ImGui debug panels over the game, with its official `imgui_impl_vulkan` and `imgui_impl_sdl3` backends | Stats, toggles and tuning values on screen, without a key for each one. Useful for tuning the game UI below. The UI prototypes worked without it, so it no longer has to come first |
| 2 | Later: an own renderer in place of `imgui_impl_vulkan`, on the game UI's 2D pipeline | For the learning. No speed gain at this scale |

From the same prototype, 2026-11-14. It used Dear ImGui 1.92.0, drew a panel in Scene1, took a click
without moving the camera, and survived a resize. Estimate: row 1, 1 to 2 sessions; row 2, 4 to 6
sessions.

Outline considerations for row 1:

- ImGui ships as source files: its core and the two backends go in `external/imgui`, compiled into
  the game.
- The ImGui context lives in `app`, as a member of `Application` declared before the renderer, so it
  starts before the Vulkan backend and outlives it.
- Every ImGui Vulkan call stays inside `vulkan/` (architecture rule 1). `DrawFrame` takes an
  `ImDrawData*`, an ImGui type, not a Vulkan one. `GPUContext` needs a `GetInstance()`.
- The prototype drew the UI from a second command buffer per frame slot, in the same submit after the
  scene's, with a barrier in between and no semaphore.
- Input order: app keys first, then ImGui's events, then `InputState`, gated by `WantCaptureKeyboard`
  and `WantCaptureMouse`. One gate covers every system (architecture rule 8).

For row 2: the Khronos tutorial (Building a Simple Engine, GUI chapter) writes its own renderer but
leaves out its pipeline and shaders. ImGui's vertex (`ImDrawVert`: 2D position, UV, packed colour)
can be the game UI's vertex, so one 2D pipeline draws both.

**Things to watch out for**, from the prototype:

- **Key capture.** Once an ImGui window has focus, `WantCaptureKeyboard` stays on. The prototype
  checked it before the app keys, and F5 stopped hiding the UI.
- **Held state too.** Gating only the events is not enough: while ImGui wants the mouse or keyboard,
  `InputState`'s held keys and buttons must be cleared, or the camera moves during a slider drag.
- **Flush bug in 1.92.0.** The font texture upload flushes a range that is not a multiple of
  `nonCoherentAtomSize` (`imgui_impl_vulkan.cpp:786`): one validation `[ERROR]` per upload.
  `MinAllocationSize` does not cover it. A newer release may fix it (not checked); otherwise a
  one-line patch.
- **Fixed colour format.** The ImGui pipeline is built for the swapchain's format. A rebuild that
  changed the format would leave it stale; today the format never changes.
- **sRGB swapchain.** Expected washed-out colours did not show in the screenshots. Check again with
  custom style colours.
- **Not for player menus.** ImGui works as a stopgap HUD (images, hand-driven animation), but its
  keyboard and controller navigation is built for tools.

### Game UI

Rewritten on 2026-12-16 from the three UI prototypes (docs/findings: `2026-12-ui-clay-prototype.md`,
`2026-12-relations-prototype.md`, `2026-12-ui-entities-prototype.md`). The old rows map to the new:
1 to 1, 3 to 2, 4 to 5, 2 to 6, 5 to 7. Each row holds a feature with a user: a part with no user of
its own sits inside the row that needs it.

| # | builds | why |
|---|---|---|
| 1 | The 2D quad pipeline: a `UiDrawList` of plain vertices in `ImDrawVert`'s layout, one draw per run of quads that share a texture and a clip rectangle, texture 0 a white pixel. The UI pass draws last, with no depth test and with alpha blending | Every row below draws through it. Using `ImDrawVert`'s layout lets ImGui row 2 share the pipeline. Game code fills the list as it fills the `DrawList`, and no Vulkan type reaches game code |
| 2 | Text from a font atlas baked with `stb_truetype`: ASCII at 14, 18, 24 and 32 px in one 512×512 texture, and `MeasureUiText` for sizes | Counters and labels, one quad per letter. Clay needs the measure function |
| 3 | Direct health bars: a world anchor projects each unit's head to the screen (points behind the camera skipped), and two `AddUiRect` calls draw the bar, before the laid-out UI so menus cover it. Fog of war decides which units get a bar, and filters (damaged only, selected, hold Alt) pick among them. A smooth drain eases a shown value toward the real one with `MATH::ExponentialDecay` (`include/math/Interpolation.h`), in Update | Settled 2026-12-13: fixed-size bars drawn over everything suit the high top-down camera. 500 bars cost 0.036 ms. Clay bars cost 0.45 ms at 455, so bars stay out of Clay and off the UI node tree. Rejected: billboards with the depth test off. They look the same and cost 0.005 ms, but need the bar pass after the sky and more shader work. Overturn: direct bars past about 0.2 ms in Release at the game's largest NPC count |
| 4 | UI nodes as entities, laid out by Clay. **Clay bridge:** a World resource that owns Clay's memory and context. Only `.cpp` files in the `ui` module include `clay.h`, and only the bridge reads Clay's draw commands. **Nodes:** `UiNodeComponent` (sizing, padding, gap, direction, alignment, `hidden`) and components for floating, background, border, text and opacity, with `UiRectComponent` as the result. Children use the `parent+depth` hierarchy. `LayOutUiNodes` walks each tree through the child lists, declares it to Clay and writes each box back. `DrawUiNodes` turns boxes into quads in tree order. Both skip on change ticks. Menus spawn and despawn through the command buffer. Each screen's build code is one function that takes a parent and returns the ids of the nodes it made. Every node carries its screen's tag. Hiding a subtree marks its root only. Game systems write plain data (`AbilityCooldowns`, `HealthComponent`) and UI systems read it, so game code never names the UI. First screens: the ability bar and the pause menu. Needs ECS, Relationships row 1, and comes with ECS, Change ticks row 1 | For screens that change rarely: menus, HUD frames, inventories. An idle screen costs almost nothing, opening a menu is a 2 µs spawn, and removing the root clears the whole screen. Clay lays out the ability bar and the pause menu in about 0.02 ms together, and a layout change took one or two lines. Clay stays over Taffy or Yoga: row 8 gets per-screen skipping without a layout library that keeps its own tree. Bars scan by default; a hook fits a rare change with few readers, such as a boss bar. The build function keeps the door open for templates (ECS, Worth weighing row 2). Bevy 0.20 also keeps UI nodes as entities, laid out by Taffy |
| 5 | Menus: a state machine of screens and a selected button, fed by `InputState`. The mouse hovers and clicks buttons, tested against each node's `UiRectComponent` | A Warcraft III-style game runs on the mouse, so the mouse comes first. A keyboard and a controller move the same selection. Prototype 1's pause menu moved it with Up and Down and wrapped |
| 6 | Sprite atlases: one texture holding many HUD pieces, picked by UV rectangle | One texture means fewer binds. `Texture` already loads PNGs, so no new image parsing |
| 7 | Animation: flipbooks (frames over time change the UV rectangle) and tweens (a value from A to B with an easing curve) | A health icon breaking is a flipbook; one popping in is a tween. Both only feed quad fields, so the renderer does not change |
| 8 | One Clay context per screen. Each screen lays out only when its own nodes change. Lower each context's element count to fit its screen: a context holds 6.1 MB at Clay's default of 8,192 elements | Without it, a changing menu clock re-lays out every screen. Prototype 3's stage 3f cut a menu clock from 0.557 to 0.047 ms per frame, but the saving came from the 500 bars that stay out of Clay in the game. Build it once the UI passes about 200 nodes, or a full layout passes 0.1 ms. A tag per screen works for a few screens; many screens need a `(UiScreen, n)` pair and a query term for pairs |
| 9 | The node layout reads node columns per chunk, in place of 4 to 6 `GetComponent` calls per node | The next cost to cut if UI on entities grows. A frame that lays out 500 bars' worth of nodes costs 27% more than prototype 1's direct Clay calls |
| 10 | A radial fill: a triangle fan in `UiDrawList` that covers a slot by a fraction, for cooldown clocks. Comes with row 4's ability bar, its first user | A new draw shape, not a new system. The cooldown stores the tick it ends on, and the UI turns the time left into the fraction each frame |

Profile Clay if a real screen's layout passes 0.1 ms. Prototype 2 measured Clay 19% slower at 500
bars after its archetype key change, which touches no Clay code. Nobody profiled it. The cause may
be code and memory placement, which no code change controls. At the 0.02 ms the real screens cost,
19% is about 0.004 ms.

## Debug tools

### Persistent debug lines

| # | builds | why |
|---|---|---|
| 1 | A line added with a lifetime that `core/debug` keeps between frames | A system outside Extract could then draw once. Step 4b draws its pick ray each frame from a `PickRayComponent` instead. Unreal's `DrawDebugLine` takes a persistent flag and a lifetime (from memory, not checked) |

### A shipping build

From physics step 4a's design, 2026-10-27. Debug drawing (the `core/debug` line helpers and debug
systems such as `DrawColliders`) runs in every build today, turned on and off at runtime with keys, the
way PhysX ships its visualization switched off.

| # | builds | why |
|---|---|---|
| 1 | A define of its own for debug drawing, such as `VKN_DEBUG_DRAW`, wrapping the helpers and the lines that register debug systems, once the engine has a shipping configuration | Not `_DEBUG`: the wires are wanted in optimized builds too, for example while profiling a physics bug in Release. Unreal does the same, wrapping debug drawing in `UE_ENABLE_DEBUG_DRAWING` and removing it only from Shipping builds. An environment variable cannot do this job: it picks settings at runtime but cannot take code out of the binary |

### Automated game tests

From 2026-11-05. `scripts/run-game.ps1` drives the game from outside: it sends keys and mouse input
through Windows and photographs the window. Its first runs found a real crash (Scene1's world arena
fills at startup). It needs the desktop and the window's focus, its timing is wall-clock time, and its
screenshots depend on the screen. These rows move the same job inside the engine, so a run needs no
desktop and plays the same frames every time.

| # | builds | why |
|---|---|---|
| 1 | Input replay: a file of "frame N: this input" that fills `InputState` instead of SDL | Input enters in one place (STATE.md, architecture rule 8), so a replay changes nothing else. With the fixed step, a replay plays the same frames on every run, with no focus or desktop |
| 2 | Frame capture: the renderer saves a frame to a PNG on request | An exact image of what the GPU drew, with no screen, window border or DPI in it |
| 3 | Image compare: save a known-good image once, compare each run against it | Catches visual changes no log shows. Needs 1 and 2, so the same frames give the same image |
| 4 | `run-game.ps1` starts the exe with a replay file, and the PowerShell input goes | Once 1 and 2 exist, the script only starts, waits and reads the summary |

## Networking

### After the Boss Fight Scene

| # | builds | why |
|---|---|---|
| 1 | Prediction for the client's own movement, with reconciliation | The Boss Fight Scene moves the local player only after a round trip to the server. Prediction moves it at once, and reconciliation corrects it when the server disagrees |
| 2 | A listen server: a server World and a client World in one process | One player hosts with no second program. Per-World resources (STATE.md rule 12) already allow two Worlds |
| 3 | Client authority over its own movement | Needs no reconciliation, but trusts the client, which is fine for co-op |
| 4 | Delta snapshots, in bevy_replicon 0.45.9's shape: spawns, despawns and component adds and removes go in one reliable message per tick, and only changed values go unreliably. The client sends an ack (a small message that says "I received the snapshot of tick N"), and the server sends each value again until the client's ack covers it ([ServerChannel](https://docs.rs/bevy_replicon/latest/bevy_replicon/shared/backend/channels/enum.ServerChannel.html)) | E5 sends every entity's full state in each snapshot: 37 bytes an entity, about 222 KB/s per client at 100 entities and 60 Hz, near GNS's 256 KB/s cap. A survival map is mostly still things (trees, buildings, items on the ground), which cost bytes only once with delta. Needs a way to find what changed: compare with the snapshot the client acked (Source's way), or a change version per chunk in the ECS (Unity's way, from memory). ECS, Change ticks row 1 is the start of the second: it stamps whole columns, so networking would need a finer stamp, per chunk or per row. Settle it with a benchmark. Also replaces E5.7's "missing from the snapshot means gone" with explicit despawns. Split the changes into messages of one packet each, as replicon does: one entity's data never spans two messages, and the client applies each message on its own, so a lost packet loses only its own entities. E5 sends one message, and GNS drops all of it when any of its packets is lost (dev-notes/snapshots.md, E5.4). Also decide which copies carry E6's `ServerTransformHistoryComponent`: in E6 every copy does, 256 bytes each, but still things (trees, buildings, items) never blend. Give it only to kinds that move, or add it when a copy first moves |
| 5 | A hash map for the `ServerEntity` lookup | E5.8 chose an array indexed by server index, 1.6 to 1.8 times faster than a map. With interest filtering, a client sees few of the server's entities, and the array wastes memory sized to the server's highest index. Switch when the server's peak entity count is about 10 times what one client sees. `ServerEntityMap` keeps the switch to one file (dev-notes/snapshots.md, E5.8) |
| 6 | A lower snapshot send rate, 30 or 20 Hz | E5.2 sends a snapshot every 60 Hz tick. Battle royales send at 20 to 30 Hz (Apex 20 Hz, Fortnite about 30). Lower it when more players or entities push E8's KB/s line or the server time per client over budget. `NET::kSnapshotIntervalTicks` is the one line to change |
| 7 | Replicated components instead of a kind byte, in bevy_replicon 0.45.9's shape. Both sides call one shared registration list, and a component's place in that list is its ID on the wire ([docs](https://docs.rs/bevy_replicon/latest/bevy_replicon/)). Each snapshot entry lists the registered components the entity has, as ID plus data. A client system per marker adds the visuals, such as "a copy with `WolfTag` and no `RenderableComponent` gets the wolf mesh", by scanning as house rule 7 prefers, where replicon uses an observer. Components that hold an entity map it through `ServerEntityMap` on arrival | E5.5 sends a `ReplicatedKind` byte, and the client turns it into a mesh, a material and a scale. A kind says what a thing is, fixed at spawn. State that changes, such as a door's open flag or a wolf's health, would need extra fields per kind and a `switch` on the kind in both the writer and the reader. Move when the first kind needs data beyond its transform. The registration order replaces hashed type IDs for this, so it does not need ECS Hardening row 8. One-time happenings such as "player 5 opened the door" go as separate server messages, because a late joiner needs the state, not the history |
| 8 | Map entities spawned by both sides and matched to each other, as bevy_replicon 0.45.9's `Signature` matches a server entity to one the client already spawned ([docs](https://docs.rs/bevy_replicon/latest/bevy_replicon/)) | E5.10 has each side spawn the scenery on its own, with no link between them. That works only while the scenery never changes. A survival map has trees that get chopped and doors that open, so the client must know which of its local entities is which server entity. Replicon's docs also name it for projectiles a client predicted, so they do not end up as two entities |
| 9 | A server restart that clears only the fight: mark the fight's entities and destroy only those, so the connection entities and their players' links survive | R runs `world.Clear()`, which would also wipe the server's connection entities (dev-notes/input-messages.md, E4.11's trap). E5.11 allows R offline only. The survival game needs it for a new round or a map reset |
| 10 | Lag compensation for instant hits. The server keeps a short history of each hittable entity's collider (about 250 ms). Each input carries the client's render time, its `RenderTick` from E6.4. When an instant attack arrives, the server rewinds the targets to that render time, checks the hit there, and returns them to the present. Valve's Source Multiplayer Networking page describes the same: the server "knows about client entity interpolation" | A client draws others about 100 ms in the past: the network trip plus E6's interpolation delay. An instant attack aimed at the drawn target misses the server's present one. The survival game's bat swing is one: "was the target inside the arc" resolves at once, like hitscan. A swing with an active window over several frames is one instant check per frame, each rewound. Projectiles the server moves, as in E7, need none. The cost moves to the target: it can be hit after it reached cover on its own screen. Cap the rewind so a high-ping client cannot reach far into the past |
| 11 | An interpolation delay that adapts to measured jitter, as Unity Netcode for Entities does (`InterpolationDelayJitterScale`, 1.25 times the jitter, with the change per frame capped by `InterpolationDelayMaxDeltaTicksFraction`). The client measures how much snapshot arrival times spread, and sets E6.4's delay to cover it plus a loss margin. The delay changes slowly, through the same speed correction, so time never runs backward. E6.3's history must hold the largest delay allowed | E6.4 fixes the delay at 5 ticks (83 ms). In the prototype (branch `proto/e6-render-clock`, `findings.md`) under GNS's fake jitter capped at 80 ms, 1 to 3 frames a second starved, because the jitter matched the delay. A fixed delay is either too short for a bad line or too long for a good one, and the survival game's 8 players will each have their own line. Build when E8's stats line shows starved frames on real connections |
| 12 | Projectiles sent as a spawn event: `{ serverEntity, tick, position, velocity, kind }` once, reliably, and the client moves the projectile itself. A despawn event ends it early, on a hit | E7 sends each projectile's full state every tick, 37 bytes for 90 ticks, about 3.3 KB per shot, though it flies in a straight line at a fixed speed. At 8 players, 64 live projectiles push a snapshot to about 2.7 KB, 3 packets, about 162 KB/s per client and 1.3 MB/s of server upload, estimates from E5.3's layout (dev-notes/networked-shooting.md, E7.4). Needs the client to simulate projectiles, which the Boss Fight Scene's client never does. Build when E8's KB/s line passes about 200 KB/s per client, or loss from split snapshots shows on screen, after row 6's lower send rate |
| 13 | Headless bot clients for load tests: `--connect host --bot` runs the client with no window and no renderer, and sends scripted input (move in a circle, hold an aim) in place of the keyboard. Many can run on one PC or spread over several. Bots are fake players for testing only: enemy AI runs on the server as entities and systems, as the boss does, and reaches clients through snapshots | The networking plan's `NetBench` (dev-notes/lag-test.md, E8.6) puts 8 client Worlds in one process, which shares GNS's global fake settings and skips the real `Application` path. Bots test the real program, each with its own fake network, at player counts past 8. Build when a soak test (hours of play) or more than 8 players needs it |
| 14 | Entity references inside replicated components: rewrite each server entity into the local handle as a packet loads, as EnTT's `continuous_loader` does, or keep the `NET::ServerEntity` in the component and look it up on each access, as Unreal sends `FNetworkGUID`s | A replicated component that points at another entity, such as a target or a parent, holds a slot index that means nothing on the client: each World numbers its entities in its own creation order. The networking plan's snapshots carry only transforms, so nothing needed it (dev-notes/snapshots.md, "Snapshots"). Row 7's replicated components bring the first one. `ParentComponent` (ECS, Relationships row 1) is a likely first case: an NPC sent with its weapon as a child |
| 15 | Input repeats: each input message also carries the last 3 inputs, so the server fills a gap from the next message that arrives | E4.10's trigger, set by E8.5 and moved by E8.7's first run: a longest miss run of 4 or more in a `check-lag.ps1` read at 5% server loss. At 5%, chance alone gives 4 in a row about once in 180 reads. The first runs read 2 and 3, with 0 held frames (dev-notes/lag-test.md). A one-tick press, such as a jump or a bat swing, is lost whole today when its input is lost |

## Input

| # | builds | why |
|---|---|---|
| 1 | Controller support | Effort small (a guess from 2026-09-27). Does not change the ECS. Low for the target game: a Warcraft III-style game runs on the mouse, and the UI's mouse input sits in Game UI row 5 |

`PlayerCommandComponent` already holds the game commands (move, aim), written once per frame by
`ApplyLocalInputSystem` from `InputState` (dev-notes/boss-fight-scene.md, E2.3, and dev-notes/input-messages.md, E4.8). A controller writes the same component, so
no Fixed system changes. dev-notes/physics-scene.md has the input design it builds on.

## Audio

| # | builds | why |
|---|---|---|
| 1 | Audio | Effort small to medium (a guess from 2026-09-27). Does not change the ECS. The audio system is the one place allowed to keep "what changed since last frame" state, as house rule 7's exception for a retained API says |

## Platform

| # | builds | why |
|---|---|---|
| 1 | File I/O | Effort small to medium (a guess from 2026-09-27). Does not change the ECS |

Row 2, DLLs, was dropped on 2026-12-16: nothing in the plan needs them.

## Miscellaneous

Small changes that can land between any two steps.

| # | builds | why |
|---|---|---|
| 3 | A way to pass settings to a scene | Scene3 read autoplay from an environment variable |
| 4 | Settle whether borderless fullscreen tears with Vulkan on this machine | In the Pacing Scene, IMMEDIATE never showed a clear tear, even at cap 100 and cap 30 in fullscreen (dev-notes/live-fps-and-pacing-scene.md, step 7). Windows may still compose the image. If so, the IMMEDIATE and FIFO_RELAXED settings show no tearing, and only exclusive fullscreen or a driver setting would |
| 5 | An action-mapping layer for the app keys | `Application::HandleEvent` writes every key into `InputState.pressed` before it checks for F1 to F4, G, Ctrl+P, Ctrl+L, Ctrl+K and Alt+Enter, so systems still see app keys. Ctrl+K (shadows) joined them (dev-notes/present-mode-and-fullscreen.md, step 4, decision 5) |

/*
 * Tests for the physics systems: PickBodiesSystem, the systems that draw the pick ray, the grab line and the
 * colliders, and the systems that dangle a held body. PhysicsTests covers the math they call.
 *
 * Also the 2d collision system, with a walk around the tutorial island's real walls.
 *
 * The last case runs the real PhysicsScene with a fake asset loader and prints what its World's arena needs.
 *
 * InputState.h includes SDL, so this target links it. It opens no window and needs no GPU.
 *
 * One program, one test: it counts its own checks and returns non zero if any of them fail.
 */

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <memory>
#include <sstream>
#include <streambuf>
#include <string>
#include <vector>

#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>

#include "MMath.h"
#include "QMath.h"
#include "VMath.h"
#include "core/AssetLoader.h"
#include "core/ModelLibrary.h"
#include "core/Camera.h"
#include "core/Components.h"
#include "core/DrawList.h"
#include "core/InputState.h"
#include "core/debug/DebugLines.h"
#include "core/time/FixedStep.h"
#include "ecs/Entity.h"
#include "ecs/Phase.h"
#include "ecs/Query.h"
#include "ecs/SystemRegistry.h"
#include "ecs/World.h"
#include "net/SnapshotInterpolationClock.h"
#include "physics/Collision2D.h"
#include "physics/Components.h"
#include "physics/Ray.h"
#include "physics/RigidBody.h"
#include "physics/systems/ApplyForcesSystem.h"
#include "physics/systems/ApplyMouseConstraintSystem.h"
#include "physics/systems/ResolveCollisions2DSystem.h"
#include "physics/systems/DrawCollidersSystem.h"
#include "physics/systems/DrawGrabLineSystem.h"
#include "physics/systems/DrawPickRaySystem.h"
#include "physics/systems/PickBodiesSystem.h"
#include "physics/systems/UpdateOrientationSystem.h"
#include "physics/systems/UpdatePositionSystem.h"
#include "scenes/PhysicsScene.h"
#include "scenes/TutorialIsland/TutorialIslandLayout.h"

namespace
{
    int checks = 0;
    int failures = 0;

    constexpr const char* Pass = "\x1b[1;32m";
    constexpr const char* Fail = "\x1b[1;91m";
    constexpr const char* Reset = "\x1b[0m";

    /** How far apart two floats may be and still count as equal in these tests. */
    constexpr float kTolerance = 1.0e-3f;

    /** The time one fixed step takes */
    constexpr float kStep = FixedStep::kFixedTimeStep;

    /** The test window's size, and the pixel in its centre */
    const MATH::Vec2 kWindowSize(800.0f, 600.0f);
    const MATH::Vec2 kCentre(400.0f, 300.0f);

    /** Prints one named expectation, and remembers whether it held. */
    void Check(const char* what, const bool held)
    {
        ++checks;
        if (!held) ++failures;
        std::cout << (held ? "  pass  " : "  FAIL  ") << what << "\n";
    }

    /** @return true if two floats differ by less than kTolerance */
    bool Near(const float a, const float b)
    {
        return std::abs(a - b) < kTolerance;
    }

    /** @return true if two vectors differ by less than kTolerance on every axis */
    bool Near(const MATH::Vec3& a, const MATH::Vec3& b)
    {
        return Near(a.x, b.x) && Near(a.y, b.y) && Near(a.z, b.z);
    }

    /** Keeps std::cout quiet while it lives, because PickBodiesSystem prints a line per click */
    class MutedOutput
    {
    public:
        MutedOutput() : previous(std::cout.rdbuf(sink.rdbuf()))
        {
        }

        ~MutedOutput() { std::cout.rdbuf(previous); }

        MutedOutput(const MutedOutput&) = delete;
        MutedOutput& operator=(const MutedOutput&) = delete;

    private:
        std::ostringstream sink;
        std::streambuf* previous;
    };

    /** @return the input of the frame where the left button goes down on a pixel */
    InputState LeftPress(const MATH::Vec2& pixel)
    {
        InputState input;
        input.windowSize = kWindowSize;
        input.mousePosition = pixel;
        input.mousePressed[SDL_BUTTON_LEFT] = true;
        input.mouseHeld[SDL_BUTTON_LEFT] = true;
        return input;
    }

    /** @return the input of a later frame with the left button still down */
    InputState LeftHold(const MATH::Vec2& pixel)
    {
        InputState input = LeftPress(pixel);
        input.mousePressed[SDL_BUTTON_LEFT] = false;
        return input;
    }

    /** @return the input of a frame with no button down */
    InputState NoButtons(const MATH::Vec2& pixel)
    {
        InputState input;
        input.windowSize = kWindowSize;
        input.mousePosition = pixel;
        return input;
    }

    /** A World with every physics system in PhysicsScene's order. Its camera sits at the origin and looks down -Z */
    struct PhysicsWorld
    {
        World world{WorldConfig{64, 1024 * 1024}};
        SystemRegistry systems{world};
        Entity pickRay;

        PhysicsWorld()
        {
            world.GetResources().Insert<Camera>();
            systems.Add(Phase::Update, std::make_unique<PickBodiesSystem>(world));
            systems.Add(Phase::Fixed, std::make_unique<ApplyForcesSystem>(world));
            systems.Add(Phase::Fixed, std::make_unique<ApplyMouseConstraintSystem>(world));
            systems.Add(Phase::Fixed, std::make_unique<UpdatePositionSystem>(world));
            systems.Add(Phase::Fixed, std::make_unique<UpdateOrientationSystem>(world));
            pickRay = world.CreateEntity(PHYSICS::PickRayComponent{});
        }

        /** Creates a body at rest with this collider, mass 2 and an inertia tensor of 1 on each axis */
        template <typename Collider>
        Entity Body(const MATH::Vec3& position, const Collider& collider, const float scale = 1.0f)
        {
            return world.CreateEntity(
                TransformComponent{.position = position, .scale = MATH::Vec3(scale, scale, scale)},
                collider,
                PHYSICS::VelocityComponent{},
                PHYSICS::AngularVelocityComponent{},
                PHYSICS::MassPropertiesComponent{.mass = 2.0f});
        }

        /** Creates a body whose collider is a cube with sides of 1 metre */
        Entity Box(const MATH::Vec3& position, const float scale = 1.0f)
        {
            return Body(position, PHYSICS::BoxColliderComponent{}, scale);
        }

        /** Runs the Update phase, where picking happens, with this input */
        void Update(const InputState& input)
        {
            const MutedOutput muted;
            world.GetResources().Set<InputState>(input);
            systems.RunPhase(Phase::Update, kStep);
        }

        /** Runs the Fixed phase this many times */
        void FixedSteps(const int count)
        {
            for (int i = 0; i < count; ++i) systems.RunPhase(Phase::Fixed, kStep);
        }

        bool IsPicked(const Entity entity) const { return world.HasComponent<PHYSICS::PickedComponent>(entity); }
        bool IsDynamic(const Entity entity) const { return world.HasComponent<PHYSICS::DynamicBodyTag>(entity); }

        const PHYSICS::PickedComponent& Picked(const Entity entity)
        {
            return *world.GetComponent<PHYSICS::PickedComponent>(entity);
        }

        const PHYSICS::PickRayComponent& LastRay() { return *world.GetComponent<PHYSICS::PickRayComponent>(pickRay); }
        MATH::Vec3 Position(const Entity entity) { return world.GetComponent<TransformComponent>(entity)->position; }

        MATH::Vec3 Velocity(const Entity entity)
        {
            return world.GetComponent<PHYSICS::VelocityComponent>(entity)->metresPerSecond;
        }

        MATH::Vec3 Spin(const Entity entity)
        {
            return world.GetComponent<PHYSICS::AngularVelocityComponent>(entity)->radiansPerSecond;
        }

        /** @return where the grabbed point of a held body is now, in world space */
        MATH::Vec3 GrabbedPoint(const Entity entity)
        {
            return ModelMatrix(*world.GetComponent<TransformComponent>(entity)) * Picked(entity).localPoint;
        }

        /** Runs one drawing system by itself, and returns the lines it added */
        template <typename DrawSystem>
        std::vector<LineVertex> Draw()
        {
            DebugLines lines;
            world.GetResources().Set<DebugLinesTarget>({.lines = &lines});
            SystemRegistry drawing(world);
            drawing.Add(Phase::Extract, std::make_unique<DrawSystem>(world));
            drawing.RunPhase(Phase::Extract, kStep);
            world.GetResources().Set<DebugLinesTarget>({});
            return {lines.begin(), lines.end()};
        }
    };

    /** A World where bodies move on the ground and block each other, in TutorialIslandScene's order */
    struct GroundWorld
    {
        World world{WorldConfig{128, 1024 * 1024}};
        SystemRegistry systems{world};

        GroundWorld()
        {
            systems.Add(Phase::Fixed, std::make_unique<UpdatePositionSystem>(world));
            systems.Add(Phase::Fixed, std::make_unique<ResolveCollisions2DSystem>(world));
        }

        /** Creates a body with this 2d collider that walks at this velocity */
        template <typename Collider>
        Entity Walker(const MATH::Vec3& position, const MATH::Vec3& velocity, const Collider& collider)
        {
            return world.CreateEntity(TransformComponent{.position = position},
                                      PHYSICS::VelocityComponent{.metresPerSecond = velocity}, collider);
        }

        /** Creates a wall. It has no velocity component, so it can never move */
        Entity Wall(const WallPlacement& wall)
        {
            return world.CreateEntity(TransformComponent{.position = wall.position, .orientation = wall.orientation},
                                      PHYSICS::RectangleColliderComponent{.halfExtents = wall.halfExtents});
        }

        /** Runs the Fixed phase this many times */
        void FixedSteps(const int count)
        {
            for (int i = 0; i < count; ++i) systems.RunPhase(Phase::Fixed, kStep);
        }

        MATH::Vec3 Position(const Entity entity) { return world.GetComponent<TransformComponent>(entity)->position; }

        /**
         * Walks an entity in a straight line at the player's speed
         * @return true when it gets within 0.15 m of the target before the time runs out
         */
        bool WalkTo(const Entity entity, const float x, const float z)
        {
            constexpr float kSpeed = 6.0f;
            constexpr int kMaxSteps = 600;
            for (int step = 0; step < kMaxSteps; ++step)
            {
                const MATH::Vec3 position = Position(entity);
                const MATH::Vec3 offset(x - position.x, 0.0f, z - position.z);
                const float distance = MATH::VMath::mag(offset);
                if (distance < 0.15f) return true;
                world.GetComponent<PHYSICS::VelocityComponent>(entity)->metresPerSecond = offset * (kSpeed / distance);
                FixedSteps(1);
            }
            return false;
        }
    };

    /** An asset loader that loads nothing, so a scene can be created without a GPU */
    class FakeAssetLoader : public AssetLoader
    {
    public:
        MeshHandle CreateCube() override { return {0}; }
        MeshHandle CreateMesh(const std::string&) override { return {1}; }
        ModelHandle CreateModel(const std::string&) override { return {}; }
        const ModelLibrary& GetModelLibrary() const override { return modelLibrary; }
        std::uint32_t GetAnimationClip(const ModelHandle, const std::string&) const override { return 0; }
        TextureHandle CreateTexture(const std::string&) override { return {0}; }
        MaterialHandle CreateMaterial(const MaterialDesc&) override { return {0}; }
        CubeMapHandle CreateCubemap(const std::string&) override { return {}; }

        ModelLibrary modelLibrary;
    };

    /** The number of shapes PhysicsScene spawns */
    constexpr std::size_t kSceneShapes = 6;

    /** Runs one frame of a scene as Application does: input, one fixed step, Update, then Extract */
    void RunSceneFrame(Scene& scene, const InputState& input)
    {
        const MutedOutput muted;
        DrawList drawList;
        DebugLines lines;
        Resources& resources = scene.GetWorld().GetResources();
        resources.Set<InputState>(input);
        resources.Set<FixedTickCount>({.ticks = 1});
        scene.GetSystems().RunPhase(Phase::Fixed, kStep);
        resources.Set<FixedStepAlpha>({.alpha = 0.0f});
        resources.Set<NET::SnapshotInterpolationEnabled>({.on = true});
        scene.GetSystems().RunPhase(Phase::Update, kStep);
        resources.Set<DrawListTarget>({.list = &drawList});
        resources.Set<DebugLinesTarget>({.lines = &lines});
        scene.GetSystems().RunPhase(Phase::Extract, kStep);
        resources.Set<DrawListTarget>({});
        resources.Set<DebugLinesTarget>({});
    }

    /** @return every shape in the scene, sorted by x */
    std::vector<Entity> SceneShapes(World& world)
    {
        std::vector<Entity> shapes;
        Query bodies(world, COMPONENTS::MaskOf<TransformComponent, PHYSICS::MassPropertiesComponent>());
        bodies.ForEachChunk([&](const ChunkView chunk)
        {
            shapes.insert(shapes.end(), chunk.Entities(), chunk.Entities() + chunk.Count());
        });
        /* ForEachChunk groups the shapes by archetype, so sort by x to get the same shape at the same index each time */
        std::ranges::sort(shapes, {}, [&](const Entity shape)
        {
            return world.GetComponent<TransformComponent>(shape)->position.x;
        });
        return shapes;
    }

    /** Puts the scene's camera 5 metres in front of a shape, so the centre pixel is on it */
    void LookAtShape(World& world, const Entity shape)
    {
        const MATH::Vec3 target = world.GetComponent<TransformComponent>(shape)->position;
        world.GetResources().Get<Camera>().view = MATH::MMath::translate(-(target + MATH::Vec3(0.0f, 0.0f, 5.0f)));
    }
}

int main()
{
    std::cout << "PhysicsSystemTests\n\n";

    /* =============== Picking =============== */

    std::cout << "TEST CASE: a click on a box picks it\n";
    {
        PhysicsWorld test;
        const Entity box = test.Box(MATH::Vec3(0.0f, 0.0f, -5.0f));

        test.Update(NoButtons(kCentre));
        Check("moving the mouse over the box picks nothing", !test.IsPicked(box) && !test.IsDynamic(box));
        test.Update(LeftHold(kCentre));
        Check("a button that was already down picks nothing", !test.IsPicked(box) && !test.IsDynamic(box));

        test.Update(LeftPress(kCentre));
        Check("a press picks the box", test.IsPicked(box));
        Check("a press also adds DynamicBodyTag", test.IsDynamic(box));
        Check("localPoint is on the box's front face", Near(test.Picked(box).localPoint, MATH::Vec3(0.0f, 0.0f, 0.5f)));
        Check("grabT is the distance to the face, 4.5 m", Near(test.Picked(box).grabT, 4.5f));
        Check("mouseTarget starts on the clicked point",
              Near(test.Picked(box).mouseTarget, MATH::Vec3(0.0f, 0.0f, -4.5f)));
        Check("the pick ray records the hit", test.LastRay().hasHit && Near(test.LastRay().t, 4.5f));
        Check("the pick ray starts at the camera and points down -Z",
              Near(test.LastRay().ray.origin, MATH::Vec3(0.0f, 0.0f, 0.0f)) &&
              Near(test.LastRay().ray.direction, MATH::Vec3(0.0f, 0.0f, -1.0f)));
    }

    std::cout << "\nTEST CASE: every collider shape can be picked\n";
    {
        const MATH::Vec3 position(0.0f, 0.0f, -5.0f);

        PhysicsWorld withSphere;
        const Entity sphere = withSphere.Body(position, PHYSICS::SphereColliderComponent{.radius = 1.0f});
        withSphere.Update(LeftPress(kCentre));
        Check("a sphere of radius 1 is hit at 4 m",
              withSphere.IsPicked(sphere) && Near(withSphere.Picked(sphere).grabT, 4.0f));

        PhysicsWorld withCylinder;
        const Entity cylinder =
            withCylinder.Body(position, PHYSICS::CylinderColliderComponent{.radius = 0.7f, .halfHeight = 1.0f});
        withCylinder.Update(LeftPress(kCentre));
        Check("a cylinder of radius 0.7 is hit at 4.3 m",
              withCylinder.IsPicked(cylinder) && Near(withCylinder.Picked(cylinder).grabT, 4.3f));

        PhysicsWorld withCapsule;
        const Entity capsule =
            withCapsule.Body(position, PHYSICS::CapsuleColliderComponent{.radius = 0.6f, .halfHeight = 1.0f});
        withCapsule.Update(LeftPress(kCentre));
        Check("a capsule of radius 0.6 is hit at 4.4 m",
              withCapsule.IsPicked(capsule) && Near(withCapsule.Picked(capsule).grabT, 4.4f));
    }

    std::cout << "\nTEST CASE: the nearest body wins, whichever shape the system tests first\n";
    {
        /* The system tests boxes, then spheres, then cylinders, then capsules */
        PhysicsWorld boxInFront;
        const Entity nearBox = boxInFront.Box(MATH::Vec3(0.0f, 0.0f, -5.0f));
        const Entity farSphere =
            boxInFront.Body(MATH::Vec3(0.0f, 0.0f, -9.0f), PHYSICS::SphereColliderComponent{.radius = 1.0f});
        const Entity farCylinder = boxInFront.Body(MATH::Vec3(0.0f, 0.0f, -13.0f), PHYSICS::CylinderColliderComponent{});
        const Entity farCapsule = boxInFront.Body(MATH::Vec3(0.0f, 0.0f, -17.0f), PHYSICS::CapsuleColliderComponent{});
        boxInFront.Update(LeftPress(kCentre));
        Check("a box in front of the other shapes is picked", boxInFront.IsPicked(nearBox));
        Check("the shapes behind it are not",
              !boxInFront.IsPicked(farSphere) && !boxInFront.IsPicked(farCylinder) && !boxInFront.IsPicked(farCapsule));

        PhysicsWorld capsuleInFront;
        const Entity farBox = capsuleInFront.Box(MATH::Vec3(0.0f, 0.0f, -9.0f));
        const Entity nearCapsule =
            capsuleInFront.Body(MATH::Vec3(0.0f, 0.0f, -5.0f), PHYSICS::CapsuleColliderComponent{});
        capsuleInFront.Update(LeftPress(kCentre));
        Check("a capsule in front of a box is picked, and the box is not",
              capsuleInFront.IsPicked(nearCapsule) && !capsuleInFront.IsPicked(farBox));

        /* Both creation orders, so neither the first nor the last body in a chunk wins by its place alone */
        const auto nearerWins = [](const auto& collider)
        {
            const MATH::Vec3 nearPlace(0.0f, 0.0f, -5.0f);
            const MATH::Vec3 farPlace(0.0f, 0.0f, -9.0f);

            PhysicsWorld nearFirst;
            const Entity firstNear = nearFirst.Body(nearPlace, collider);
            const Entity secondFar = nearFirst.Body(farPlace, collider);
            nearFirst.Update(LeftPress(kCentre));

            PhysicsWorld farFirst;
            const Entity firstFar = farFirst.Body(farPlace, collider);
            const Entity secondNear = farFirst.Body(nearPlace, collider);
            farFirst.Update(LeftPress(kCentre));

            return nearFirst.IsPicked(firstNear) && !nearFirst.IsPicked(secondFar) &&
                farFirst.IsPicked(secondNear) && !farFirst.IsPicked(firstFar);
        };
        Check("of two boxes in one chunk, the nearer is picked", nearerWins(PHYSICS::BoxColliderComponent{}));
        Check("of two spheres in one chunk, the nearer is picked", nearerWins(PHYSICS::SphereColliderComponent{}));
        Check("of two cylinders in one chunk, the nearer is picked", nearerWins(PHYSICS::CylinderColliderComponent{}));
        Check("of two capsules in one chunk, the nearer is picked", nearerWins(PHYSICS::CapsuleColliderComponent{}));
    }

    std::cout << "\nTEST CASE: the pixel decides what is picked\n";
    {
        PhysicsWorld test;
        const Entity above = test.Box(MATH::Vec3(0.0f, 1.5f, -5.0f));
        const Entity right = test.Box(MATH::Vec3(1.5f, 0.0f, -5.0f));

        /* With a 45 degree view, 1.5 m at 5 m is 217 pixels from the centre */
        test.Update(LeftPress(MATH::Vec2(400.0f, 83.0f)));
        Check("a click in the upper half picks the box above", test.IsPicked(above) && !test.IsPicked(right));
        test.Update(LeftPress(MATH::Vec2(617.0f, 300.0f)));
        Check("a click on the right picks the box on the right", test.IsPicked(right));
        test.Update(LeftPress(MATH::Vec2(400.0f, 517.0f)));
        Check("a click in the lower half picks nothing", !test.IsPicked(above) && !test.IsPicked(right));
    }

    std::cout << "\nTEST CASE: scale changes what is picked\n";
    {
        PhysicsWorld test;
        const Entity flat = test.Box(MATH::Vec3(0.0f, 0.0f, -3.0f), 0.0f);
        const Entity big = test.Box(MATH::Vec3(0.0f, 0.0f, -5.0f), 2.0f);
        test.Update(LeftPress(kCentre));
        Check("a body with scale 0 is skipped", !test.IsPicked(flat));
        Check("a box at scale 2 is hit at 4 m", test.IsPicked(big) && Near(test.Picked(big).grabT, 4.0f));
        Check("localPoint is in the shape's own space, at scale 1",
              Near(test.Picked(big).localPoint, MATH::Vec3(0.0f, 0.0f, 0.5f)));
    }

    std::cout << "\nTEST CASE: a click that hits nothing\n";
    {
        PhysicsWorld test;
        const Entity box = test.Box(MATH::Vec3(3.0f, 0.0f, -5.0f));
        test.Update(LeftPress(kCentre));
        Check("nothing is picked", !test.IsPicked(box) && !test.IsDynamic(box));
        Check("the pick ray records a miss at the far plane",
              !test.LastRay().hasHit && Near(test.LastRay().t, Camera{}.farPlane));
    }

    std::cout << "\nTEST CASE: a held body follows the mouse, and a release drops it\n";
    {
        PhysicsWorld test;
        const Entity box = test.Box(MATH::Vec3(0.0f, 0.0f, -5.0f));
        test.Update(LeftPress(kCentre));

        const MATH::Vec2 moved(500.0f, 200.0f);
        test.Update(LeftHold(moved));
        const PHYSICS::Ray ray = PHYSICS::MakePickRay(moved, kWindowSize, Camera{});
        Check("mouseTarget moves with the mouse, at the same distance along the ray",
              Near(test.Picked(box).mouseTarget, ray.PointAt(4.5f)));
        Check("the grabbed point on the body stays the same",
              Near(test.Picked(box).localPoint, MATH::Vec3(0.0f, 0.0f, 0.5f)));
        Check("the pick ray stays where the click was", Near(test.LastRay().ray.direction, MATH::Vec3(0.0f, 0.0f, -1.0f)));

        test.Update(NoButtons(moved));
        Check("a release removes PickedComponent", !test.IsPicked(box));
        Check("a release leaves DynamicBodyTag, so the body falls", test.IsDynamic(box));
    }

    std::cout << "\nTEST CASE: other clicks while a body is held\n";
    {
        PhysicsWorld test;
        const Entity centre = test.Box(MATH::Vec3(0.0f, 0.0f, -5.0f));
        const Entity right = test.Box(MATH::Vec3(1.5f, 0.0f, -5.0f));

        test.Update(LeftPress(kCentre));
        InputState rightPress = LeftHold(kCentre);
        rightPress.mousePressed[SDL_BUTTON_RIGHT] = true;
        test.Update(rightPress);
        Check("a right press drops the body with the left button still down", !test.IsPicked(centre));

        test.Update(LeftPress(kCentre));
        test.Update(LeftPress(MATH::Vec2(617.0f, 300.0f)));
        Check("a press on another body moves the pick to it", test.IsPicked(right) && !test.IsPicked(centre));
        test.Update(LeftPress(MATH::Vec2(617.0f, 300.0f)));
        Check("a second press on the held body keeps it picked", test.IsPicked(right));
    }

    /* =============== Drawing =============== */

    std::cout << "\nTEST CASE: DrawPickRaySystem draws the last click\n";
    {
        PhysicsWorld test;
        Check("no click yet draws nothing", test.Draw<DrawPickRaySystem>().empty());

        test.Update(LeftPress(kCentre));
        const std::vector<LineVertex> miss = test.Draw<DrawPickRaySystem>();
        Check("a miss draws one line", miss.size() == 2);
        Check("the line runs from the camera to the far plane",
              miss.size() == 2 && Near(miss[0].position, MATH::Vec3(0.0f, 0.0f, 0.0f)) &&
              Near(miss[1].position, MATH::Vec3(0.0f, 0.0f, -Camera{}.farPlane)));

        const Entity box = test.Box(MATH::Vec3(0.0f, 0.0f, -5.0f));
        test.Update(LeftPress(kCentre));
        const std::vector<LineVertex> hit = test.Draw<DrawPickRaySystem>();
        Check("a hit draws the ray and a cross of three lines", test.IsPicked(box) && hit.size() == 8);
        const MATH::Vec3 hitPoint(0.0f, 0.0f, -4.5f);
        Check("the ray stops at the hit", hit.size() == 8 && Near(hit[1].position, hitPoint));
        bool isCrossCentred = hit.size() == 8;
        for (std::size_t i = 2; i + 1 < hit.size(); i += 2)
        {
            isCrossCentred = isCrossCentred && Near((hit[i].position + hit[i + 1].position) * 0.5f, hitPoint);
        }
        Check("each line of the cross has its middle on the hit", isCrossCentred);
    }

    std::cout << "\nTEST CASE: DrawGrabLineSystem draws from the grabbed point to the mouse\n";
    {
        PhysicsWorld test;
        const Entity box = test.Box(MATH::Vec3(0.0f, 0.0f, -5.0f), 2.0f);
        Check("nothing held draws nothing", test.Draw<DrawGrabLineSystem>().empty());

        test.Update(LeftPress(kCentre));
        test.Update(LeftHold(MATH::Vec2(500.0f, 200.0f)));
        const std::vector<LineVertex> line = test.Draw<DrawGrabLineSystem>();
        Check("a held body draws one line", line.size() == 2);
        Check("the line starts at the grabbed point in world space",
              line.size() == 2 && Near(line[0].position, MATH::Vec3(0.0f, 0.0f, -4.0f)));
        Check("the line ends at the mouse target",
              line.size() == 2 && Near(line[1].position, test.Picked(box).mouseTarget));

        test.Update(NoButtons(kCentre));
        Check("a dropped body draws nothing", test.Draw<DrawGrabLineSystem>().empty());
    }

    std::cout << "\nTEST CASE: DrawCollidersSystem colours the held body\n";
    {
        PhysicsWorld test;
        test.Box(MATH::Vec3(0.0f, 0.0f, -5.0f));
        test.Box(MATH::Vec3(3.0f, 0.0f, -5.0f));
        const MATH::Vec3 green(0.0f, 1.0f, 0.0f);
        const MATH::Vec3 yellow(1.0f, 1.0f, 0.0f);
        const auto countColour = [](const std::vector<LineVertex>& lines, const MATH::Vec3& colour)
        {
            return std::ranges::count_if(lines, [&](const LineVertex& vertex) { return Near(vertex.color, colour); });
        };

        const std::vector<LineVertex> before = test.Draw<DrawCollidersSystem>();
        Check("two boxes draw 24 green lines", before.size() == 48 && countColour(before, green) == 48);

        test.Update(LeftPress(kCentre));
        const std::vector<LineVertex> after = test.Draw<DrawCollidersSystem>();
        Check("the held box turns yellow and the other stays green",
              after.size() == 48 && countColour(after, yellow) == 24 && countColour(after, green) == 24);
    }

    /* =============== Dangling =============== */

    std::cout << "\nTEST CASE: ApplyForcesSystem moves only bodies with DynamicBodyTag\n";
    {
        PhysicsWorld test;
        const Entity resting = test.Box(MATH::Vec3(0.0f, 5.0f, 0.0f));
        const Entity falling = test.Box(MATH::Vec3(3.0f, 5.0f, 0.0f));
        test.world.AddComponent<PHYSICS::DynamicBodyTag>(falling);
        const MATH::Vec3 spin(0.0f, 2.0f, 0.0f);
        test.world.GetComponent<PHYSICS::AngularVelocityComponent>(falling)->radiansPerSecond = spin;
        test.world.GetComponent<PHYSICS::AngularVelocityComponent>(resting)->radiansPerSecond = spin;

        /* The same body with no AngularVelocityComponent, which the system must leave alone */
        const Entity noSpin = test.world.CreateEntity(TransformComponent{}, PHYSICS::VelocityComponent{},
                                                      PHYSICS::MassPropertiesComponent{}, PHYSICS::DynamicBodyTag{});

        test.FixedSteps(1);
        const MATH::Vec3 expected = PHYSICS::ApplyForces(MATH::Vec3(), 2.0f, kStep);
        Check("one step gives the velocity ApplyForces returns", Near(test.Velocity(falling), expected));
        Check("that velocity points down", test.Velocity(falling).y < 0.0f);
        Check("drag slows its spin", Near(test.Spin(falling), PHYSICS::ApplyAngularDrag(spin, kStep)));
        Check("UpdatePositionSystem uses the new velocity in the same step",
              Near(test.Position(falling), MATH::Vec3(3.0f, 5.0f, 0.0f) + expected * kStep));
        Check("a body with no DynamicBodyTag stays in place",
              Near(test.Position(resting), MATH::Vec3(0.0f, 5.0f, 0.0f)) && Near(test.Velocity(resting), MATH::Vec3()));
        Check("a body with no DynamicBodyTag keeps its spin", Near(test.Spin(resting), spin));
        Check("a body with no AngularVelocityComponent is skipped", Near(test.Velocity(noSpin), MATH::Vec3()));

        const MATH::Quaternion turned = test.world.GetComponent<TransformComponent>(resting)->orientation;
        const MATH::Quaternion expectedTurn = PHYSICS::UpdateOrientation(MATH::Quaternion(), spin, kStep);
        Check("UpdateOrientationSystem turns it by its spin", Near(MATH::QMath::dot(turned, expectedTurn), 1.0f) &&
              Near(turned.j, expectedTurn.j) && turned.j > 0.0f);
    }

    std::cout << "\nTEST CASE: ApplyMouseConstraintSystem pulls only the held body\n";
    {
        PhysicsWorld test;
        const Entity held = test.Box(MATH::Vec3(0.0f, 0.0f, -5.0f));
        const Entity other = test.Box(MATH::Vec3(3.0f, 0.0f, -5.0f));
        const PHYSICS::PickedComponent picked{
            .localPoint = MATH::Vec3(0.5f, 0.0f, 0.5f), .grabT = 4.5f, .mouseTarget = MATH::Vec3(0.5f, 0.1f, -4.5f)
        };
        test.world.AddComponent<PHYSICS::PickedComponent>(held, picked);
        const MATH::Vec3 spin(0.0f, 0.0f, 1.0f);
        test.world.GetComponent<PHYSICS::AngularVelocityComponent>(held)->radiansPerSecond = spin;

        const TransformComponent before = *test.world.GetComponent<TransformComponent>(held);
        const auto [linear, angular] = PHYSICS::MouseConstraint(
            before, picked.localPoint, picked.mouseTarget, PHYSICS::MassPropertiesComponent{.mass = 2.0f},
            MATH::Vec3(), PHYSICS::ApplyGripDamping(spin, kStep), kStep);
        test.FixedSteps(1);
        Check("the velocity is what MouseConstraint returns", Near(test.Velocity(held), linear));
        Check("the spin is damped by the grip first, then pulled", Near(test.Spin(held), angular));
        Check("the pull is upward, toward the target", test.Velocity(held).y > 0.0f);
        Check("a body that is not held does not move",
              Near(test.Velocity(other), MATH::Vec3()) && Near(test.Position(other), MATH::Vec3(3.0f, 0.0f, -5.0f)));

        test.world.GetComponent<PHYSICS::AngularVelocityComponent>(held)->radiansPerSecond =
            MATH::Vec3(0.0f, 500.0f, 0.0f);
        test.FixedSteps(1);
        Check("the spin of a held body stops at 12 rad/s", Near(MATH::VMath::mag(test.Spin(held)), 12.0f));
    }

    std::cout << "\nTEST CASE: pick, dangle, drag and drop, through every system\n";
    {
        PhysicsWorld test;
        const Entity box = test.Box(MATH::Vec3(0.0f, 0.0f, -5.0f));

        /* 58 pixels above the centre is 0.4 m above the box's centre, so the box is held near its top edge */
        const MATH::Vec2 nearTop(400.0f, 242.0f);
        test.Update(LeftPress(nearTop));
        Check("the click holds the box above its centre", test.IsPicked(box) && test.Picked(box).localPoint.y > 0.2f);
        const auto hold = [&](const MATH::Vec2& pixel, const int frames)
        {
            for (int i = 0; i < frames; ++i)
            {
                test.Update(LeftHold(pixel));
                test.FixedSteps(1);
            }
        };

        hold(nearTop, 600);
        Check("after 10 s the grabbed point is still at the mouse",
              MATH::VMath::mag(test.GrabbedPoint(box) - test.Picked(box).mouseTarget) < 0.05f);
        Check("the box hangs below the point that holds it", test.Position(box).y < test.GrabbedPoint(box).y - 0.5f);

        hold(MATH::Vec2(550.0f, 242.0f), 600);
        Check("10 s after the mouse moved, the grabbed point is at the new place",
              MATH::VMath::mag(test.GrabbedPoint(box) - test.Picked(box).mouseTarget) < 0.05f &&
              test.GrabbedPoint(box).x > 0.5f);

        const float dropHeight = test.Position(box).y;
        test.Update(NoButtons(nearTop));
        test.FixedSteps(60);
        Check("1 s after the release the box has fallen more than 3 m", test.Position(box).y < dropHeight - 3.0f);
    }

    /* =============== 2d collision =============== */

    std::cout << "\nTEST CASE: a creature that walks into another one stops, and the other one never moves\n";
    {
        const PHYSICS::CircleColliderComponent circle{.radius = 1.0f};
        const MATH::Vec3 still(0.0f, 0.0f, 0.0f);

        GroundWorld test;
        const Entity player = test.Walker(MATH::Vec3(-4.0f, 2.0f, 0.0f), MATH::Vec3(6.0f, 0.0f, 0.0f), circle);
        const Entity dummy = test.Walker(still, still, circle);
        test.FixedSteps(120);
        Check("the player stops where the circles touch, at the same height",
              Near(test.Position(player), MATH::Vec3(-2.0f, 2.0f, 0.0f)));
        Check("the dummy is still at the start", MATH::VMath::mag(test.Position(dummy)) == 0.0f);

        /* The system lists circles before rectangles, so here the walker is the second body of the pair */
        GroundWorld swapped;
        const Entity box = swapped.Walker(MATH::Vec3(-4.0f, 0.0f, 0.0f), MATH::Vec3(6.0f, 0.0f, 0.0f),
                                          PHYSICS::RectangleColliderComponent{.halfExtents = MATH::Vec2(0.5f, 0.5f)});
        const Entity standing = swapped.Walker(still, still, circle);
        swapped.FixedSteps(120);
        Check("a rectangle that walks into a circle stops too",
              Near(swapped.Position(box), MATH::Vec3(-1.5f, 0.0f, 0.0f)) &&
              MATH::VMath::mag(swapped.Position(standing)) == 0.0f);

        GroundWorld meeting;
        const Entity left = meeting.Walker(MATH::Vec3(-3.0f, 0.0f, 0.0f), MATH::Vec3(6.0f, 0.0f, 0.0f), circle);
        const Entity right = meeting.Walker(MATH::Vec3(3.0f, 0.0f, 0.0f), MATH::Vec3(-6.0f, 0.0f, 0.0f), circle);
        meeting.FixedSteps(120);
        Check("two that walk at the same speed meet in the middle",
              Near(meeting.Position(left).x, -1.0f) && Near(meeting.Position(right).x, 1.0f));
    }

    std::cout << "\nTEST CASE: a creature slides along a wall\n";
    {
        const PHYSICS::CircleColliderComponent circle{.radius = 1.0f};
        GroundWorld test;
        const Entity wall = test.Wall({.halfExtents = MATH::Vec2(8.0f, 0.5f)});
        const Entity player = test.Walker(MATH::Vec3(-3.0f, 0.0f, -4.0f), MATH::Vec3(3.0f, 0.0f, 3.0f), circle);
        test.FixedSteps(120);
        Check("it stops at the wall, and keeps its whole speed along it",
              Near(test.Position(player), MATH::Vec3(3.0f, 0.0f, -1.5f)));
        Check("the wall never moves", MATH::VMath::mag(test.Position(wall)) == 0.0f);

        /* Only the order rectangle, cone has a ComputePenetration, so the system swaps this pair and flips the push */
        GroundWorld swapped;
        swapped.Wall({.halfExtents = MATH::Vec2(8.0f, 0.5f)});
        const Entity cone = swapped.Walker(MATH::Vec3(0.0f, 0.0f, -4.0f), MATH::Vec3(0.0f, 0.0f, 3.0f),
                                           PHYSICS::ConeColliderComponent{.reach = 1.0f, .halfAngleRadians = 0.8f});
        swapped.FixedSteps(120);
        Check("a cone that walks into the wall stops at its arc",
              Near(swapped.Position(cone), MATH::Vec3(0.0f, 0.0f, -1.5f)));

        /* Twelve walkers push toward the same wall, so the ones behind press on the ones in front */
        GroundWorld crowd;
        crowd.Wall({.halfExtents = MATH::Vec2(8.0f, 0.5f)});
        std::vector<Entity> walkers;
        for (int i = 0; i < 12; ++i)
        {
            const MATH::Vec3 start(2.1f * static_cast<float>(i % 4) - 3.0f, 0.0f, -3.0f - 2.1f * static_cast<float>(i / 4));
            walkers.push_back(crowd.Walker(start, MATH::Vec3(0.0f, 0.0f, 6.0f), circle));
        }
        bool outside = true;
        for (int step = 0; step < 120; ++step)
        {
            crowd.FixedSteps(1);
            for (const Entity walker : walkers) outside = outside && crowd.Position(walker).z < -1.5f + kTolerance;
        }
        Check("a crowd never pushes anyone into the wall", outside);
    }

    std::cout << "\nTEST CASE: a wall of any shape stops a creature, also in the gap next to a standing one\n";
    {
        /* A round wall, a creature that stands beside it, and one that walks into the gap between them. The wall must
         * be the last check, or the standing creature pushes the walker into it */
        const PHYSICS::CircleColliderComponent roundWall{.radius = 3.0f};
        const PHYSICS::RectangleColliderComponent box{.halfExtents = MATH::Vec2(0.5f, 0.5f)};
        float deepest = 0.0f;
        bool standingStayed = true;
        for (int spot = 0; spot < 12; ++spot)
        {
            for (int lane = 0; lane < 12; ++lane)
            {
                GroundWorld test;
                test.world.CreateEntity(TransformComponent{}, roundWall);
                const MATH::Vec3 beside(1.6f + 0.15f * static_cast<float>(spot), 0.0f, -3.6f);
                const Entity standing = test.Walker(beside, MATH::Vec3(0.0f, 0.0f, 0.0f), box);
                const Entity walker = test.Walker(MATH::Vec3(0.2f * static_cast<float>(lane), 0.0f, -7.0f),
                                                  MATH::Vec3(0.0f, 0.0f, 6.0f), box);
                test.FixedSteps(120);

                const TransformComponent end{.position = test.Position(walker)};
                const MATH::Vec2 push = PHYSICS::ComputePenetration(TransformComponent{}, roundWall, end, box);
                deepest = std::max(deepest, MATH::VMath::mag(push));
                standingStayed = standingStayed && Near(test.Position(standing), beside);
            }
        }
        Check("the walker never ends up inside the round wall", deepest < kTolerance);
        Check("the standing creature never moves", standingStayed);
    }

    std::cout << "\nTEST CASE: the player can walk around the tutorial island\n";
    {
        /* The same circle as the player in TutorialIslandScene */
        const PHYSICS::CircleColliderComponent circle{.radius = 1.0f};
        const MATH::Vec3 spawn(5.0f, 0.0f, 0.0f);
        GroundWorld test;
        for (const WallPlacement& wall : kSceneWalls) test.Wall(wall);
        const Entity player = test.Walker(spawn, MATH::Vec3(0.0f, 0.0f, 0.0f), circle);

        test.FixedSteps(1);
        Check("no wall covers the player's start", Near(test.Position(player), spawn));
        Check("it walks through the north gate to the cove",
              test.WalkTo(player, -2.0f, -9.0f) && test.WalkTo(player, -2.2f, -15.0f));
        Check("it walks back and through the west gate",
              test.WalkTo(player, -2.0f, -9.0f) && test.WalkTo(player, -5.0f, -5.0f) &&
              test.WalkTo(player, -14.0f, -5.3f));
        Check("it walks past the west plaza to the south",
              test.WalkTo(player, -14.5f, 3.0f) && test.WalkTo(player, -12.0f, 5.5f) &&
              test.WalkTo(player, -10.0f, 8.6f) && test.WalkTo(player, -6.0f, 12.5f) &&
              test.WalkTo(player, -1.5f, 12.0f) && test.WalkTo(player, -1.0f, 19.5f));
        Check("it walks up to the east plaza and back to the start",
              test.WalkTo(player, 10.0f, 19.0f) && test.WalkTo(player, 10.2f, 12.0f) &&
              test.WalkTo(player, 13.0f, 7.5f) && test.WalkTo(player, spawn.x, spawn.z));
        Check("the lagoon stops it", !test.WalkTo(player, 6.0f, -14.0f));
    }

    /* =============== PhysicsScene =============== */

    std::cout << "\nTEST CASE: PhysicsScene stays inside its World's arena\n";
    {
        PhysicsScene scene;
        FakeAssetLoader loader;
        World& world = scene.GetWorld();
        Check("the scene is created with a fake asset loader", scene.OnCreate(loader));
        const std::size_t afterCreate = world.MemoryStats().arena.highWater;
        Check("it spawns six shapes", SceneShapes(world).size() == kSceneShapes);

        /*
         * Picks the shapes in all 720 orders, because the order decides how many archetypes hold rows at once.
         * Each order runs twice: once with a release between two shapes, and once going straight to the next.
         */
        InputState respawn;
        respawn.pressed[SDL_SCANCODE_R] = true;
        std::array<std::size_t, kSceneShapes> order{0, 1, 2, 3, 4, 5};
        std::size_t picks = 0;
        std::size_t missedPicks = 0;
        do
        {
            for (const bool releaseBetween : {true, false})
            {
                /* A delta time of 0 keeps the fly camera still if someone holds a key during the test */
                scene.Update(0.0f, respawn);
                const std::vector<Entity> shapes = SceneShapes(world);
                for (const std::size_t index : order)
                {
                    LookAtShape(world, shapes[index]);
                    /* Update runs after the fixed step, so the shape must not move between the aim and the click */
                    RunSceneFrame(scene, LeftHold(kCentre));
                    LookAtShape(world, shapes[index]);
                    world.GetResources().Set<InputState>(LeftPress(kCentre));
                    {
                        const MutedOutput muted;
                        scene.GetSystems().RunPhase(Phase::Update, kStep);
                    }
                    ++picks;
                    if (!world.HasComponent<PHYSICS::PickedComponent>(shapes[index])) ++missedPicks;
                    RunSceneFrame(scene, LeftHold(kCentre));
                    if (releaseBetween) RunSceneFrame(scene, NoButtons(kCentre));
                }
                RunSceneFrame(scene, NoButtons(kCentre));
            }
        }
        while (std::ranges::next_permutation(order).found);

        const WorldMemoryStats memory = world.MemoryStats();
        Check("all 8,640 clicks picked the shape they aimed at", picks == 8640 && missedPicks == 0);
        Check("no allocation fell back to the heap", memory.resource.fromHeap == 0);
        std::cout << "  arena after OnCreate " << afterCreate << " bytes, peak " << memory.arena.highWater << " of "
            << memory.arena.capacity << " bytes, " << world.Snapshot().archetypeCount << " archetypes\n";
        scene.OnDestroy();
    }

    std::cout << "\n" << (failures ? Fail : Pass)
        << checks - failures << " of " << checks << " checks passed" << Reset << "\n";

    return failures == 0 ? 0 : 1;
}

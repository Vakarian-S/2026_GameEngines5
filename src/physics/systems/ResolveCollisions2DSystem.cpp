#include "physics/systems/ResolveCollisions2DSystem.h"
#include "VMath.h"
#include "core/Components.h"
#include "math/VectorMath.h"
#include "physics/Collision2D.h"
#include "physics/Components.h"

#include <algorithm>
#include <variant>
#include <vector>

namespace
{
    /** Any Collider available */
    using Shape = std::variant<
        const PHYSICS::CircleColliderComponent*,
        const PHYSICS::RectangleColliderComponent*,
        const PHYSICS::ConeColliderComponent*>;

    /** A body entity regardless of collider*/
    struct ShapeBody
    {
        TransformComponent* transform;
        const PHYSICS::VelocityComponent* velocity;
        Shape shape;
    };

    /** Adds every entity of one query to the list */
    template <typename Collider>
    void AddBodies(Query& query, std::vector<ShapeBody>& bodies)
    {
        query.ForEachChunk([&bodies](ChunkView chunk)
        {
            TransformComponent* transforms = chunk.Column<TransformComponent>();
            const Collider* colliders = chunk.Column<Collider>();
            const PHYSICS::VelocityComponent* velocities = chunk.TryColumn<PHYSICS::VelocityComponent>();
            const uint32_t rows = chunk.Count();
            for (uint32_t row = 0; row < rows; ++row)
            {
                bodies.push_back({&transforms[row], velocities ? &velocities[row] : nullptr, &colliders[row]});
            }
        });
    }

    /** @return the body's velocity on the ground, or zero when it has none */
    MATH::Vec2 GroundVelocity(const ShapeBody& body)
    {
        return body.velocity ? PHYSICS::ToPlane(body.velocity->metresPerSecond) : MATH::Vec2();
    }

    /** For static objects that don't compare each other */
    bool IsMoving(const ShapeBody& body)
    {
        return MATH::VMath::mag(GroundVelocity(body)) > MATH::kVerySmall;
    }

    /** Moves a body on the ground. Its height stays the same */
    void Move(const ShapeBody& body, const MATH::Vec2& offset)
    {
        body.transform->position.x += offset.x;
        body.transform->position.z += offset.y;
    }

    /**
     * Calls the ComputePenetration that matches the two shapes. When only the opposite order exists, such as
     * circle against rectangle for a rectangle and a circle, it swaps them and flips the push
     */
    template <typename ShapeA, typename ShapeB>
    MATH::Vec2 FindPushInEitherOrder(const TransformComponent& a, const ShapeA& shapeA,
                                     const TransformComponent& b, const ShapeB& shapeB)
    {
        if constexpr (requires { PHYSICS::ComputePenetration(a, shapeA, b, shapeB); })
            return PHYSICS::ComputePenetration(a, shapeA, b, shapeB);
        else
            return -PHYSICS::ComputePenetration(b, shapeB, a, shapeA);
    }

    /** @return the push that moves body a out of body b, or zero when they do not touch */
    MATH::Vec2 FindPush(const ShapeBody& a, const ShapeBody& b)
    {
        return std::visit([&a, &b](const auto* shapeA, const auto* shapeB)
        {
            return FindPushInEitherOrder(*a.transform, *shapeA, *b.transform, *shapeB);
        }, a.shape, b.shape);
    }

    /**
    * Finds how much of the push body a takes. The body that walks into the other one takes more
    * @param direction the push's direction, with length 1. It points from b to a
    * @return 1 when a takes the whole push, and 0 when b does
    */
    float PushShareOfA(const ShapeBody& a, const ShapeBody& b, const MATH::Vec2& direction)
    {
        const float speedIntoB = std::max(0.0f, -MATH::Dot(GroundVelocity(a), direction));
        const float speedIntoA = std::max(0.0f, MATH::Dot(GroundVelocity(b), direction));
        const float total = speedIntoB + speedIntoA;
        if (total > MATH::kVerySmall) return speedIntoB / total;

        /* They overlap, but neither walks into the other. A standing body still never moves */
        if (IsMoving(a) && IsMoving(b)) return 0.5f;
        return IsMoving(a) ? 1.0f : 0.0f;
    }
}

ResolveCollisions2DSystem::ResolveCollisions2DSystem(World& world) :
    System("ResolveCollisions2D",
           COMPONENTS::MaskOf<
               TransformComponent,
               PHYSICS::CircleColliderComponent,
               PHYSICS::RectangleColliderComponent,
               PHYSICS::ConeColliderComponent,
               PHYSICS::VelocityComponent
           >(),
           COMPONENTS::MaskOf<TransformComponent>()),
    circles(world, COMPONENTS::MaskOf<TransformComponent, PHYSICS::CircleColliderComponent>()),
    rectangles(world, COMPONENTS::MaskOf<TransformComponent, PHYSICS::RectangleColliderComponent>()),
    cones(world, COMPONENTS::MaskOf<TransformComponent, PHYSICS::ConeColliderComponent>())
{
}

void ResolveCollisions2DSystem::Run(const SystemContext& context)
{
    std::vector<ShapeBody> bodies;
    bodies.reserve(circles.Count() + cones.Count() + rectangles.Count());

    AddBodies<PHYSICS::CircleColliderComponent>(circles, bodies);
    AddBodies<PHYSICS::ConeColliderComponent>(cones, bodies);
    AddBodies<PHYSICS::RectangleColliderComponent>(rectangles, bodies);

    /* Walls have no velocity. They go last, so the last checks of every creature are against the walls */
    std::ranges::stable_partition(bodies, [](const ShapeBody& body) { return body.velocity != nullptr; });

    for (std::size_t i = 0; i < bodies.size(); ++i)
    {
        for (std::size_t j = i + 1; j < bodies.size(); ++j)
        {
            const ShapeBody& a = bodies[i];
            const ShapeBody& b = bodies[j];
            if (!IsMoving(a) && !IsMoving(b)) continue;

            const MATH::Vec2 push = FindPush(a, b);
            const float depth = MATH::VMath::mag(push);
            if (depth < MATH::kVerySmall) continue;

            const float shareOfA = PushShareOfA(a, b, push / depth);
            Move(a, push * shareOfA);
            Move(b, push * (shareOfA - 1.0f));
        }
    }
}

#include "physics/Collision2D.h"

#include "QMath.h"
#include "VMath.h"
#include "core/Components.h"
#include "math/VectorMath.h"
#include "physics/Components.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace
{
    /* =============== Types =============== */
    /** A rectangle or a cone on the ground. Both use the same struct so the same code can test them */
    struct ConvexShape
    {
        /** The corners on the ground. Corner 0 of a cone is its tip */
        std::array<MATH::Vec2, 4> corners;
        /** How many corners the shape uses. A rectangle has 4 and a cone has 3 */
        std::size_t count = 0;
        /** How far the arc of a cone is from its tip. A rectangle has 0 here */
        float reach = 0.0f;
        /** Where the cone points. Its length is 1 */
        MATH::Vec2 forward;
        /** The cosine of half the cone's angle */
        float cosine = 0.0f;
    };

    /** Describes the point of a shape that is closest to the centre of a circle */
    struct ClosestPoint
    {
        /** The vector from the closest point to the centre of the circle */
        MATH::Vec2 gap;
        /** The length of the gap. It is 0 when the centre is inside the shape */
        float distance = 0.0f;
        /** The push that moves the centre to the nearest edge. Only use it when the centre is inside the shape */
        MATH::Vec2 pushToEdge;
        /** The direction out of the shape. Only use it when the centre is inside the shape */
        MATH::Vec2 outwardDirection;
    };

    /* =============== Direction and size on the plane =============== */

    /**
     * Finds where one of the entity's own axes points on the ground
     * @param transform The transform of the entity
     * @param axis The axis before the entity turns
     * @return The direction of that axis on the ground
     */
    MATH::Vec2 AxisOnPlane(const TransformComponent& transform, const MATH::Vec3& axis)
    {
        return PHYSICS::ToPlane(MATH::QMath::rotate(axis, transform.orientation));
    }

    /**
     * Finds where the right side of the entity points on the ground
     * @param transform The transform of the entity
     * @return The right direction with a length of 1
     */
    MATH::Vec2 Right(const TransformComponent& transform)
    {
        return AxisOnPlane(transform, MATH::Vec3(1.0f, 0.0f, 0.0f));
    }

    /**
     * Finds where the front of the entity points on the ground
     * @param transform The transform of the entity
     * @return The forward direction with a length of 1
     */
    MATH::Vec2 Forward(const TransformComponent& transform)
    {
        return AxisOnPlane(transform, MATH::Vec3(0.0f, 0.0f, 1.0f));
    }

    /**
     * Gets the real radius of a circle after its scale
     * @param transform The transform of the circle. Only the X scale counts
     * @param circle The circle collider
     * @return The radius in metres
     */
    float ScaledRadius(const TransformComponent& transform, const PHYSICS::CircleColliderComponent& circle)
    {
        return circle.radius * transform.scale.x;
    }

    /**
     * Gets the real half size of a rectangle after its scale
     * @param transform The transform of the rectangle. The X and Z scales count
     * @param rectangle The rectangle collider
     * @return Half the width in x and half the length in y
     */
    MATH::Vec2 ScaledHalfExtents(const TransformComponent& transform,
                                 const PHYSICS::RectangleColliderComponent& rectangle)
    {
        return {rectangle.halfExtents.x * transform.scale.x, rectangle.halfExtents.y * transform.scale.z};
    }

    /* =============== Circle against a rectangle or a cone =============== */

    /**
     * Finds the point of a rectangle that is closest to a circle
     * @param centre The centre of the circle
     * @param transform The transform of the rectangle
     * @param rectangle The rectangle collider
     * @return The closest point. It also holds the way out when the centre is inside the rectangle
     */
    ClosestPoint FindClosestToCircle(const MATH::Vec2& centre, const TransformComponent& transform,
                                     const PHYSICS::RectangleColliderComponent& rectangle)
    {
        const MATH::Vec2 right = Right(transform);
        const MATH::Vec2 forward = Forward(transform);
        const MATH::Vec2 half = ScaledHalfExtents(transform, rectangle);
        const MATH::Vec2 offset = centre - PHYSICS::ToPlane(transform.position);
        const float x = MATH::Dot(offset, right);
        const float z = MATH::Dot(offset, forward);

        ClosestPoint closest;
        const float gapX = x - std::clamp(x, -half.x, half.x);
        const float gapZ = z - std::clamp(z, -half.y, half.y);
        closest.gap = right * gapX + forward * gapZ;
        closest.distance = MATH::VMath::mag(closest.gap);

        const float roomX = half.x - std::abs(x);
        const float roomZ = half.y - std::abs(z);
        if (roomX < roomZ)
        {
            closest.outwardDirection = right * (x < 0.0f ? -1.0f : 1.0f);
            closest.pushToEdge = closest.outwardDirection * roomX;
        }
        else
        {
            closest.outwardDirection = forward * (z < 0.0f ? -1.0f : 1.0f);
            closest.pushToEdge = closest.outwardDirection * roomZ;
        }
        return closest;
    }

    /**
     * Finds the point of a cone that is closest to a circle
     * @param centre The centre of the circle
     * @param transform The transform of the cone. Its position is the tip
     * @param cone The cone collider
     * @return The closest point. It also holds the way out when the centre is inside the cone
     */
    ClosestPoint FindClosestToCircle(const MATH::Vec2& centre, const TransformComponent& transform,
                                     const PHYSICS::ConeColliderComponent& cone)
    {
        const MATH::Vec2 forward = Forward(transform);
        const MATH::Vec2 offsetBetweenCenters = centre - PHYSICS::ToPlane(transform.position);
        const float reach = cone.reach * transform.scale.x;
        const float offsetLength = MATH::VMath::mag(offsetBetweenCenters);
        const float ahead = MATH::Dot(offsetBetweenCenters, forward);

        /* The side axis points toward the centre, so the left and the right of the cone are one case */
        MATH::Vec2 side(-forward.y, forward.x);
        if (MATH::Dot(offsetBetweenCenters, side) < 0.0f) side = -side;

        const float cosine = std::cos(cone.halfAngleRadians);
        const float sine = std::sin(cone.halfAngleRadians);
        const MATH::Vec2 edge = forward * cosine + side * sine;
        const MATH::Vec2 edgeOut = side * cosine - forward * sine;

        ClosestPoint closest;
        if (ahead < offsetLength * cosine)
        {
            closest.gap = offsetBetweenCenters - edge * std::clamp(MATH::Dot(offsetBetweenCenters, edge), 0.0f, reach);
            closest.distance = MATH::VMath::mag(closest.gap);
            closest.outwardDirection = edgeOut;
            return closest;
        }

        const MATH::Vec2 outward = offsetLength > MATH::kVerySmall ? offsetBetweenCenters / offsetLength : -forward;
        if (offsetLength > reach)
        {
            closest.gap = outward * (offsetLength - reach);
            closest.distance = offsetLength - reach;
            return closest;
        }

        const float roomToEdge = -MATH::Dot(offsetBetweenCenters, edgeOut);
        const float roomToArc = reach - offsetLength;
        closest.outwardDirection = roomToEdge < roomToArc ? edgeOut : outward;
        closest.pushToEdge = closest.outwardDirection * std::min(roomToEdge, roomToArc);
        return closest;
    }

    /**
     * Finds the push that moves a circle out of a shape. Only call it when they overlap
     * @param closest The closest point of the shape to the circle
     * @param radius The radius of the circle in metres
     * @return The push for the circle
     */
    MATH::Vec2 FindCirclePush(const ClosestPoint& closest, const float radius)
    {
        if (closest.distance > MATH::kVerySmall)
            return closest.gap * ((radius - closest.distance) / closest.distance);
        return closest.pushToEdge + closest.outwardDirection * radius;
    }

    /* =============== Rectangle and cone as convex shapes =============== */

    /**
     * Turns a rectangle into a ConvexShape
     * @param transform The transform of the rectangle
     * @param rectangle The rectangle collider
     * @return A shape with four corners. Its reach is 0 because a rectangle has no arc
     */
    ConvexShape MakeConvexShape(const TransformComponent& transform,
                                const PHYSICS::RectangleColliderComponent& rectangle)
    {
        const MATH::Vec2 centre = PHYSICS::ToPlane(transform.position);
        const MATH::Vec2 half = ScaledHalfExtents(transform, rectangle);
        const MATH::Vec2 right = Right(transform) * half.x;
        const MATH::Vec2 forward = Forward(transform) * half.y;

        ConvexShape shape;
        shape.corners[0] = centre + right + forward;
        shape.corners[1] = centre + right - forward;
        shape.corners[2] = centre - right - forward;
        shape.corners[3] = centre - right + forward;
        shape.count = 4;
        return shape;
    }

    /**
     * Turns a cone into a ConvexShape
     * @param transform The transform of the cone. Its position is the tip
     * @param cone The cone collider
     * @return A shape with three corners. Corner 0 is the tip and the other two are the ends of the arc
     */
    ConvexShape MakeConvexShape(const TransformComponent& transform, const PHYSICS::ConeColliderComponent& cone)
    {
        const MATH::Vec2 tip = PHYSICS::ToPlane(transform.position);

        ConvexShape shape;
        shape.reach = cone.reach * transform.scale.x;
        shape.forward = Forward(transform);
        shape.cosine = std::cos(cone.halfAngleRadians);

        const MATH::Vec2 ahead = shape.forward * shape.cosine * shape.reach;
        const MATH::Vec2 side = Right(transform) * std::sin(cone.halfAngleRadians) * shape.reach;
        shape.corners[0] = tip;
        shape.corners[1] = tip + ahead - side;
        shape.corners[2] = tip + ahead + side;
        shape.count = 3;
        return shape;
    }

    /* =============== Convex shape against convex shape =============== */

    /** The shadow of a shape on a line. It goes from min to max */
    struct Projection
    {
        float min = std::numeric_limits<float>::max();
        float max = std::numeric_limits<float>::lowest();
    };

    /**
     * Finds the shadow of a shape on an axis
     * @param shape The shape that casts the shadow
     * @param axis The direction of the line. Its length must be 1
     * @return Where the shadow starts and where it ends
     */
    Projection ProjectOntoAxis(const ConvexShape& shape, const MATH::Vec2& axis)
    {
        Projection projection;
        for (std::size_t i = 0; i < shape.count; ++i)
        {
            const float along = MATH::Dot(shape.corners[i], axis);
            projection.min = std::min(projection.min, along);
            projection.max = std::max(projection.max, along);
        }
        if (shape.reach <= 0.0f) return projection;

        /* When the axis points into the cone's angle, the arc sticks out farther than the corners */
        const float tip = MATH::Dot(shape.corners[0], axis);
        const float ahead = MATH::Dot(shape.forward, axis);
        if (ahead >= shape.cosine) projection.max = std::max(projection.max, tip + shape.reach);
        if (-ahead >= shape.cosine) projection.min = std::min(projection.min, tip - shape.reach);
        return projection;
    }

    /**
     * Compares the shadows of two shapes in one direction. It keeps the push if it is the shortest one so far
     * @param direction The direction to test. It can have any length
     * @param a The shape that gets pushed
     * @param b The shape that stays in place
     * @param push The shortest push found so far. A shorter one replaces it
     * @param depth The length of that push. It changes together with the push
     * @return False when there is a gap between the shadows. That means the shapes do not touch
     */
    bool TestAxis(const MATH::Vec2& direction, const ConvexShape& a, const ConvexShape& b, MATH::Vec2& push,
                  float& depth)
    {
        const float length = MATH::VMath::mag(direction);
        if (length < MATH::kVerySmall) return true;

        const MATH::Vec2 axis = direction / length;
        const Projection projectionA = ProjectOntoAxis(a, axis);
        const Projection projectionB = ProjectOntoAxis(b, axis);
        const float depthAgainstAxis = projectionA.max - projectionB.min;
        const float depthAlongAxis = projectionB.max - projectionA.min;
        if (depthAgainstAxis <= 0.0f || depthAlongAxis <= 0.0f) return false;

        if (std::min(depthAgainstAxis, depthAlongAxis) >= depth) return true;
        depth = std::min(depthAgainstAxis, depthAlongAxis);
        push = depthAgainstAxis < depthAlongAxis ? -axis * depthAgainstAxis : axis * depthAlongAxis;
        return true;
    }

    /**
     * Tests two shapes in the directions that the edges of one of them face
     * @param shape The shape that gives the edges. It is the same shape as a or b
     * @param a The shape that gets pushed
     * @param b The shape that stays in place
     * @param push The shortest push found so far. A shorter one replaces it
     * @param depth The length of that push. It changes together with the push
     * @return False when one direction shows a gap. That means the shapes do not touch
     */
    bool TestEdgeNormals(const ConvexShape& shape, const ConvexShape& a, const ConvexShape& b, MATH::Vec2& push,
                         float& depth)
    {
        for (std::size_t i = 0; i < shape.count; ++i)
        {
            const MATH::Vec2 along = shape.corners[(i + 1) % shape.count] - shape.corners[i];
            if (!TestAxis(MATH::Vec2(-along.y, along.x), a, b, push, depth)) return false;
        }
        return true;
    }

    /**
     * Tests two shapes in the directions from the tip of a cone to the corners of the other shape
     * @param cone The shape that gives the tip. It is the same shape as a or b. A rectangle skips the test
     * @param other The shape that gives the corners. It is whichever of a and b is not the cone
     * @param a The shape that gets pushed
     * @param b The shape that stays in place
     * @param push The shortest push found so far. A shorter one replaces it
     * @param depth The length of that push. It changes together with the push
     * @return False when one direction shows a gap. That means the shapes do not touch
     */
    bool TestTipToCorners(const ConvexShape& cone, const ConvexShape& other, const ConvexShape& a,
                          const ConvexShape& b, MATH::Vec2& push, float& depth)
    {
        if (cone.reach <= 0.0f) return true;
        for (std::size_t i = 0; i < other.count; ++i)
            if (!TestAxis(other.corners[i] - cone.corners[0], a, b, push, depth)) return false;
        return true;
    }

    /**
     * Finds the shortest push that moves one convex shape out of another
     * @param a The shape that gets pushed
     * @param b The shape that stays in place
     * @return The push for shape a. It is zero when the shapes do not touch
     */
    MATH::Vec2 FindMinimumTranslation(const ConvexShape& a, const ConvexShape& b)
    {
        MATH::Vec2 push;
        float depth = std::numeric_limits<float>::max();
        const bool overlaps = TestEdgeNormals(a, a, b, push, depth) && TestEdgeNormals(b, a, b, push, depth) &&
            TestTipToCorners(a, b, a, b, push, depth) && TestTipToCorners(b, a, a, b, push, depth);
        return overlaps ? push : MATH::Vec2();
    }
}

MATH::Vec2 PHYSICS::ToPlane(const MATH::Vec3 point, const std::uint8_t normal)
{
    switch (normal)
    {
    case 0: return {point.y, point.z};
    case 1: return {point.x, point.z};
    default: return {point.x, point.y};
    }
}

/* =============== Overlap =============== */

bool PHYSICS::Overlap(const TransformComponent& a, const RectangleColliderComponent& colliderA,
                      const TransformComponent& b, const RectangleColliderComponent& colliderB)
{
    const MATH::Vec2 push = FindMinimumTranslation(MakeConvexShape(a, colliderA), MakeConvexShape(b, colliderB));
    return MATH::VMath::mag(push) > MATH::kVerySmall;
}

bool PHYSICS::Overlap(const TransformComponent& a, const CircleColliderComponent& colliderA,
                      const TransformComponent& b, const RectangleColliderComponent& colliderB)
{
    return FindClosestToCircle(ToPlane(a.position), b, colliderB).distance < ScaledRadius(a, colliderA);
}

bool PHYSICS::Overlap(const TransformComponent& a, const CircleColliderComponent& colliderA,
                      const TransformComponent& b, const CircleColliderComponent& colliderB)
{
    const float distance = MATH::VMath::mag(ToPlane(a.position) - ToPlane(b.position));
    return distance < ScaledRadius(a, colliderA) + ScaledRadius(b, colliderB);
}

bool PHYSICS::Overlap(const TransformComponent& a, const ConeColliderComponent& colliderA,
                      const TransformComponent& b, const ConeColliderComponent& colliderB)
{
    const MATH::Vec2 push = FindMinimumTranslation(MakeConvexShape(a, colliderA), MakeConvexShape(b, colliderB));
    return MATH::VMath::mag(push) > MATH::kVerySmall;
}

bool PHYSICS::Overlap(const TransformComponent& a, const ConeColliderComponent& colliderA,
                      const TransformComponent& b, const CircleColliderComponent& colliderB)
{
    return FindClosestToCircle(ToPlane(b.position), a, colliderA).distance < ScaledRadius(b, colliderB);
}

bool PHYSICS::Overlap(const TransformComponent& a, const ConeColliderComponent& colliderA,
                      const TransformComponent& b, const RectangleColliderComponent& colliderB)
{
    const MATH::Vec2 push = FindMinimumTranslation(MakeConvexShape(a, colliderA), MakeConvexShape(b, colliderB));
    return MATH::VMath::mag(push) > MATH::kVerySmall;
}

/* =============== Compute penetration =============== */

MATH::Vec2 PHYSICS::ComputePenetration(const TransformComponent& a, const CircleColliderComponent& colliderA,
                                       const TransformComponent& b, const RectangleColliderComponent& colliderB)
{
    if (!Overlap(a, colliderA, b, colliderB)) return {};
    return FindCirclePush(FindClosestToCircle(ToPlane(a.position), b, colliderB), ScaledRadius(a, colliderA));
}

MATH::Vec2 PHYSICS::ComputePenetration(const TransformComponent& a, const CircleColliderComponent& colliderA,
                                       const TransformComponent& b, const ConeColliderComponent& colliderB)
{
    if (!Overlap(b, colliderB, a, colliderA)) return {};
    return FindCirclePush(FindClosestToCircle(ToPlane(a.position), b, colliderB), ScaledRadius(a, colliderA));
}

MATH::Vec2 PHYSICS::ComputePenetration(const TransformComponent& a, const CircleColliderComponent& colliderA,
                                       const TransformComponent& b, const CircleColliderComponent& colliderB)
{
    if (!Overlap(a, colliderA, b, colliderB)) return {};

    const MATH::Vec2 offset = ToPlane(a.position) - ToPlane(b.position);
    const float distance = MATH::VMath::mag(offset);
    const float depth = ScaledRadius(a, colliderA) + ScaledRadius(b, colliderB) - distance;
    /* Two circles on the same spot have no direction between them, so pick one */
    const MATH::Vec2 direction = distance > MATH::kVerySmall ? offset / distance : MATH::Vec2(1.0f, 0.0f);
    return direction * depth;
}

MATH::Vec2 PHYSICS::ComputePenetration(const TransformComponent& a, const RectangleColliderComponent& colliderA,
                                       const TransformComponent& b, const ConeColliderComponent& colliderB)
{
    return FindMinimumTranslation(MakeConvexShape(a, colliderA), MakeConvexShape(b, colliderB));
}

MATH::Vec2 PHYSICS::ComputePenetration(const TransformComponent& a, const RectangleColliderComponent& colliderA,
                                       const TransformComponent& b, const RectangleColliderComponent& colliderB)
{
    return FindMinimumTranslation(MakeConvexShape(a, colliderA), MakeConvexShape(b, colliderB));
}

MATH::Vec2 PHYSICS::ComputePenetration(const TransformComponent& a, const ConeColliderComponent& colliderA,
                                       const TransformComponent& b, const ConeColliderComponent& colliderB)
{
    return FindMinimumTranslation(MakeConvexShape(a, colliderA), MakeConvexShape(b, colliderB));
}

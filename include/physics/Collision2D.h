#pragma once
#include "Vector.h"
#include <cstdint>

struct TransformComponent;

namespace PHYSICS
{
    struct ConeColliderComponent;
    struct RectangleColliderComponent;
    struct CircleColliderComponent;
    /**
     * Truncates a 3d point into a 2d point in a given plane
     * @param point 3d point to truncate
     * @param normal normal of the plane, 0 = x, 1 = y, 2 = z
     * @return Resulting 2d Point
     */
    MATH::Vec2 ToPlane(MATH::Vec3 point, std::uint8_t normal = 1);


    /**
     * Detect Overlap collision in a 2d space from 2 colliders
     * @param a TransformComponent of component A
     * @param colliderA Collider for component A
     * @param b TransformComponent of component B
     * @param colliderB Collider for component B
     * @return Boolean indicating that the two shapes overlap
     */
    bool Overlap(const TransformComponent& a, const PHYSICS::RectangleColliderComponent& colliderA,
                 const TransformComponent& b,
                 const PHYSICS::RectangleColliderComponent& colliderB);
    /**
     * Detect Overlap collision in a 2d space from 2 colliders
     * @param a TransformComponent of component A
     * @param colliderA Collider for component A
     * @param b TransformComponent of component B
     * @param colliderB Collider for component B
     * @return Boolean indicating that the two shapes overlap
     */
    bool Overlap(const TransformComponent& a, const PHYSICS::CircleColliderComponent& colliderA,
                 const TransformComponent& b,
                 const PHYSICS::RectangleColliderComponent& colliderB);
    /**
     * Detect Overlap collision in a 2d space from 2 colliders
     * @param a TransformComponent of component A
     * @param colliderA Collider for component A
     * @param b TransformComponent of component B
     * @param colliderB Collider for component B
     * @return Boolean indicating that the two shapes overlap
     */
    bool Overlap(const TransformComponent& a, const PHYSICS::CircleColliderComponent& colliderA,
                 const TransformComponent& b,
                 const PHYSICS::CircleColliderComponent& colliderB);
    /**
     * Detect Overlap collision in a 2d space from 2 colliders
     * @param a TransformComponent of component A
     * @param colliderA Collider for component A
     * @param b TransformComponent of component B
     * @param colliderB Collider for component B
     * @return Boolean indicating that the two shapes overlap
     */
    bool Overlap(const TransformComponent& a, const PHYSICS::ConeColliderComponent& colliderA,
                 const TransformComponent& b,
                 const PHYSICS::ConeColliderComponent& colliderB);
    /**
     * Detect Overlap collision in a 2d space from 2 colliders
     * @param a TransformComponent of component A
     * @param colliderA Collider for component A
     * @param b TransformComponent of component B
     * @param colliderB Collider for component B
     * @return Boolean indicating that the two shapes overlap
     */
    bool Overlap(const TransformComponent& a, const PHYSICS::ConeColliderComponent& colliderA,
                 const TransformComponent& b,
                 const PHYSICS::CircleColliderComponent& colliderB);
    /**
     * Detect Overlap collision in a 2d space from 2 colliders
     * @param a TransformComponent of component A
     * @param colliderA Collider for component A
     * @param b TransformComponent of component B
     * @param colliderB Collider for component B
     * @return Boolean indicating that the two shapes overlap
     */
    bool Overlap(const TransformComponent& a, const PHYSICS::ConeColliderComponent& colliderA,
                 const TransformComponent& b,
                 const PHYSICS::RectangleColliderComponent& colliderB);

    /**
     * Finds the shortest push that moves component A out of component B. It moves nothing itself
     * @param a TransformComponent of component A
     * @param colliderA Collider for component A
     * @param b TransformComponent of component B
     * @param colliderB Collider for component B
     * @return The push for component A, or zero when they do not overlap
     */
    MATH::Vec2 ComputePenetration(const TransformComponent& a,
                                  const PHYSICS::CircleColliderComponent& colliderA,
                                  const TransformComponent& b,
                                  const PHYSICS::RectangleColliderComponent& colliderB);
    /**
     * Finds the shortest push that moves component A out of component B. It moves nothing itself
     * @param a TransformComponent of component A
     * @param colliderA Collider for component A
     * @param b TransformComponent of component B
     * @param colliderB Collider for component B
     * @return The push for component A, or zero when they do not overlap
     */
    MATH::Vec2 ComputePenetration(const TransformComponent& a,
                                  const PHYSICS::CircleColliderComponent& colliderA,
                                  const TransformComponent& b,
                                  const PHYSICS::ConeColliderComponent& colliderB);
    /**
     * Finds the shortest push that moves component A out of component B. It moves nothing itself
     * @param a TransformComponent of component A
     * @param colliderA Collider for component A
     * @param b TransformComponent of component B
     * @param colliderB Collider for component B
     * @return The push for component A, or zero when they do not overlap
     */
    MATH::Vec2 ComputePenetration(const TransformComponent& a,
                                  const PHYSICS::CircleColliderComponent& colliderA,
                                  const TransformComponent& b,
                                  const PHYSICS::CircleColliderComponent& colliderB);
    /**
     * Finds the shortest push that moves component A out of component B. It moves nothing itself
     * @param a TransformComponent of component A
     * @param colliderA Collider for component A
     * @param b TransformComponent of component B
     * @param colliderB Collider for component B
     * @return The push for component A, or zero when they do not overlap
     */
    MATH::Vec2 ComputePenetration(const TransformComponent& a,
                                  const PHYSICS::RectangleColliderComponent& colliderA,
                                  const TransformComponent& b,
                                  const PHYSICS::ConeColliderComponent& colliderB);
    /**
     * Finds the shortest push that moves component A out of component B. It moves nothing itself
     * @param a TransformComponent of component A
     * @param colliderA Collider for component A
     * @param b TransformComponent of component B
     * @param colliderB Collider for component B
     * @return The push for component A, or zero when they do not overlap
     */
    MATH::Vec2 ComputePenetration(const TransformComponent& a,
                                  const PHYSICS::RectangleColliderComponent& colliderA,
                                  const TransformComponent& b,
                                  const PHYSICS::RectangleColliderComponent& colliderB);
    /**
     * Finds the shortest push that moves component A out of component B. It moves nothing itself
     * @param a TransformComponent of component A
     * @param colliderA Collider for component A
     * @param b TransformComponent of component B
     * @param colliderB Collider for component B
     * @return The push for component A, or zero when they do not overlap
     */
    MATH::Vec2 ComputePenetration(const TransformComponent& a,
                                  const PHYSICS::ConeColliderComponent& colliderA,
                                  const TransformComponent& b,
                                  const PHYSICS::ConeColliderComponent& colliderB);
}

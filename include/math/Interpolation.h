#pragma once

#include <cmath>
#include "Vector.h"
#include "Quaternion.h"
#include "QMath.h"

namespace MATH
{
    /** Above this dot product (about 1.6° apart) Slerp lerps and normalizes, because the sine divide loses precision */
    inline constexpr float kSlerpLerpThreshold = 0.9999f;

    /**
     * Moves from a toward b in a straight line: t = 0 gives a exactly, t = 1 gives b, and t above 1 keeps going.
     * @param current start point
     * @param target end point
     * @param t how far along, not clamped
     * @return a + t * (b - a)
     */
    inline Vec3 Lerp(const Vec3& current, const Vec3& target, const float t)
    {
        return current + t * (target - current);
    }

    /**
     * Turns from a toward b at a steady rate along the shorter way: t = 0 gives a, t = 1 gives b, t above 1 keeps turning.
     * Always returns a unit quaternion.
     * @param current start orientation, unit length
     * @param target end orientation, unit length
     * @param t how far along, not clamped
     * @return the blended orientation, unit length
     */
    inline Quaternion Slerp(const Quaternion& current, const Quaternion& target, const float t)
    {
        Quaternion end = target;
        float d = QMath::dot(current, end);

        /* q and -q are the same rotation; flipping the end keeps the turn on the shorter way */
        if (d < 0.0f)
        {
            end = -end;
            d = -d;
        }

        if (d > kSlerpLerpThreshold)
        {
            return QMath::normalize(current + (end - current) * t);
        }

        const float theta = std::atan2(std::sqrt(1.0f - d * d), d);
        const float sinTheta = std::sin(theta);
        const float weightA = std::sin((1.0f - t) * theta) / sinTheta;
        const float weightB = std::sin(t * theta) / sinTheta;
        return current * weightA + end * weightB;
    }

    /**
     * A smooth motion function that takes into account differing frame rates to keep an equal motion
     * @param current start point
     * @param target end point
     * @param decayRate exponential decay constant for the rate motion closes the gap. from slow (1) to fast (25)
     * @param dt how far along
     * @return the blended Vec3
     */
    inline Vec3 ExponentialDecay(const Vec3& current, const Vec3& target, const float decayRate, const float dt)
    {
        return target + (current - target) * exp(-decayRate * dt);
    };

    /**
     * A smooth motion function that takes into account differing frame rates to keep an equal motion
     * @param current start point
     * @param target end point
     * @param decayRate exponential decay constant for the rate motion closes the gap. from slow (1) to fast (25)
     * @param dt how far along
     * @return The blended quaternion
     */
    inline Quaternion ExponentialDecay(const Quaternion& current, const Quaternion& target, const float decayRate,
                                       const float dt)
    {
        const float t = 1 - exp(-decayRate * dt);
        return Slerp(current, target, t);
    }
}

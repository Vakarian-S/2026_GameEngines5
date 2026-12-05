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
     * @param a start point
     * @param b end point
     * @param t how far along, not clamped
     * @return a + t * (b - a)
     */
    inline Vec3 Lerp(const Vec3& a, const Vec3& b, const float t)
    {
        return a + t * (b - a);
    }

    /**
     * Turns from a toward b at a steady rate along the shorter way: t = 0 gives a, t = 1 gives b, t above 1 keeps turning.
     * Always returns a unit quaternion.
     * @param a start orientation, unit length
     * @param b end orientation, unit length
     * @param t how far along, not clamped
     * @return the blended orientation, unit length
     */
    inline Quaternion Slerp(const Quaternion& a, const Quaternion& b, const float t)
    {
        Quaternion end = b;
        float d = QMath::dot(a, end);

        /* q and -q are the same rotation; flipping the end keeps the turn on the shorter way */
        if (d < 0.0f)
        {
            end = -end;
            d = -d;
        }

        if (d > kSlerpLerpThreshold)
        {
            return QMath::normalize(a + (end - a) * t);
        }

        const float theta = std::atan2(std::sqrt(1.0f - d * d), d);
        const float sinTheta = std::sin(theta);
        const float weightA = std::sin((1.0f - t) * theta) / sinTheta;
        const float weightB = std::sin(t * theta) / sinTheta;
        return a * weightA + end * weightB;
    }
}
#pragma once

#include "core/Components.h"
#include "math/Interpolation.h"

/**
 * Blends two transforms: Lerp on position and scale, Slerp on orientation. Does not clamp t, so t above 1 guesses forward.
 * @param from the transform at t = 0
 * @param to the transform at t = 1
 * @param t how far along, not clamped
 * @return the blended transform
 */
inline TransformComponent BlendTransforms(const TransformComponent& from, const TransformComponent& to, const float t)
{
    TransformComponent result;
    result.position = MATH::Lerp(from.position, to.position, t);
    result.scale = MATH::Lerp(from.scale, to.scale, t);
    result.orientation = MATH::Slerp(from.orientation, to.orientation, t);
    return result;
}
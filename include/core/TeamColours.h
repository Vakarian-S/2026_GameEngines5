#pragma once
#include <array>
#include <cstddef>

#include "Vector.h"

/** The most colours the table holds. MAX_TEAM_COLOURS in phong.frag must match */
constexpr std::size_t kMaxTeamColours = 16;

/**
 * The colours that entities pick by their place in the table. Change an entry while the game runs, and every
 * entity that uses it changes on the next frame.
 * @remarks @c DOCS::Resource
 */
struct TeamColours
{
    /** Linear RGB, from 0 to 1. Entry 0 stays white, because every draw without a team colour uses it */
    std::array<MATH::Vec3, kMaxTeamColours> colours = {
        MATH::Vec3(1.0f, 1.0f, 1.0f),
        /* Red */
        MATH::Vec3(1.000f, 0.014f, 0.026f),
        /* Orange */
        MATH::Vec3(1.000f, 0.195f, 0.007f),
        /* Yellow */
        MATH::Vec3(1.000f, 0.578f, 0.000f),
        /* Green */
        MATH::Vec3(0.050f, 0.638f, 0.027f),
        /* Teal */
        MATH::Vec3(0.005f, 0.571f, 0.323f),
        /* Cyan */
        MATH::Vec3(0.006f, 0.578f, 0.745f),
        /* Blue */
        MATH::Vec3(0.023f, 0.125f, 1.000f),
        /* Purple */
        MATH::Vec3(0.275f, 0.036f, 1.000f),
        /* Pink */
        MATH::Vec3(1.000f, 0.078f, 0.392f)
    };
};

#pragma once

#include "core/Handles.h"
#include "MMath.h"
#include "Quaternion.h"
#include "Vector.h"
#include "VMath.h"
#include "math/VectorMath.h"

/** TransformComponent of an entity, required to build a Model Matrix */
struct TransformComponent
{
    /** Position of the unit in metres */
    MATH::Vec3 position;
    /** Scale along each of the shape's own axes. Round colliders need all three equal */
    MATH::Vec3 scale = MATH::Vec3(1.0f, 1.0f, 1.0f);
    /** Where the entity is currently facing */
    MATH::Quaternion orientation;
};

/**
 * Builds translate × rotate × scale from a TransformComponent, so meshes and wires land in the same place
 * @param transform transform component data
 * @return Model Matrix generated from the transform
 */
inline MATH::Matrix4 ModelMatrix(const TransformComponent& transform)
{
    /* Turns the mesh about its own centre first, then moves it into place. */
    return
        MATH::MMath::translate(transform.position.x, transform.position.y,
                               transform.position.z) *
        MMath::toMatrix4(transform.orientation) * MMath::scale(
            transform.scale.x, transform.scale.y, transform.scale.z);
}

/**
 * Builds the matrix that turns a mesh's normals into world space. Under non-uniform scale the model's
 * plain 3x3 tilts normals, so this is the cofactor matrix: the inverse transpose times the determinant.
 * The shader normalizes normals, so the factor drops out; there is no division, so a tiny scale cannot throw.
 * @param model the model matrix from ModelMatrix
 * @return a 3x3 that keeps normals perpendicular to their surface
 */
inline MATH::Matrix3 NormalMatrix(const MATH::Matrix4& model)
{
    /* The 3x3's columns are where the shape's x, y and z axes land */
    const MATH::Vec3 x(model[0], model[1], model[2]);
    const MATH::Vec3 y(model[4], model[5], model[6]);
    const MATH::Vec3 z(model[8], model[9], model[10]);

    /* Each cofactor column is the cross product of the other two axes */
    MATH::Vec3 xCofactor = MATH::VMath::cross(y, z);
    MATH::Vec3 yCofactor = MATH::VMath::cross(z, x);
    MATH::Vec3 zCofactor = MATH::VMath::cross(x, y);

    /* A mirroring scale makes the determinant negative, which would flip every normal inward */
    if (MATH::Dot(x, xCofactor) < 0.0f)
    {
        xCofactor = -xCofactor;
        yCofactor = -yCofactor;
        zCofactor = -zCofactor;
    }
    /* The Matrix3 constructor takes columns */
    return MATH::Matrix3(
        xCofactor.x, xCofactor.y, xCofactor.z,
        yCofactor.x, yCofactor.y, yCofactor.z,
        zCofactor.x, zCofactor.y, zCofactor.z);
}

/** Marks the entity as renderable */
struct RenderableComponent
{
    MeshHandle meshHandle;
    MaterialHandle materialHandle;
    /** False keeps the entity out of the shadow rays, so it casts no shadow but still receives them */
    bool castsShadow = true;
};

/** Marks an entity as renderable using a vknmodel */
struct ModelRenderableComponent
{
    /** Which model of the model library to draw */
    ModelHandle modelHandle{};
    /** Which entry of TeamColours tints the submeshes that take the team colour. 0 leaves them white */
    std::uint8_t teamColour = 0;
    /** False keeps the entity out of the shadow rays, so it casts no shadow but still receives them */
    bool castsShadow = true;
};

/** Marks this entity as an entity that has a model with animations to play */
struct AnimatorComponent
{
    /** Clip of the animation that is currently being played */
    std::uint32_t clip = 0;
    /** How far along the animation is the current entity at */
    float progress = 0.0f;
    /** Whether this animation loops or not.*/
    bool loops = true;
};

/** Gives the entity a fixed lifespan before being deleted*/
struct LifespanComponent
{
    std::uint64_t ticksLeft;
};

/**
 * Stores the Transform Component of the entity on the previous Step, used by render interpolation for drawing between fixed steps
 * @remarks @c DOCS::RenderInterpolation
 */
struct PreviousStepTransformComponent
{
    TransformComponent transform;
};

#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

/** Copies each opted-in entity's TransformComponent into its PreviousStepTransformComponent. Runs first in Fixed
 * @remarks @c DOCS::RenderInterpolation
 */
class StorePreviousStepTransformSystem : public System
{
public:
    /** @param world the world whose entities this system reads */
    explicit StorePreviousStepTransformSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    /** Every entity with a TransformComponent and a PreviousStepTransformComponent */
    Query entities;
};

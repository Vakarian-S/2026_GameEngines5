#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

/** Adds one draw item per part of each entity that has a TransformComponent and a ModelRenderableComponent. Runs in Extract */
class DrawModelsSystem : public System
{
public:
    /** @param world the world whose models this system reads */
    explicit DrawModelsSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    /** Every entity with a TransformComponent and a ModelRenderableComponent but no PreviousStepTransformComponent */
    Query raw;
    /** Every entity with a TransformComponent, a ModelRenderableComponent, and a PreviousStepTransformComponent */
    Query renderInterpolated;
};

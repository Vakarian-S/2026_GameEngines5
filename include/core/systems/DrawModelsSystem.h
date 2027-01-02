#pragma once
#include <cstdint>
#include <vector>

#include "core/LoadVKNModel.h"
#include "ecs/Query.h"
#include "ecs/System.h"

class ModelLibrary;
class World;
struct AnimatorComponent;
struct ModelRenderableComponent;
struct SkinningList;

class World;

/** Adds one draw item per submesh of each entity that has a TransformComponent and a ModelRenderableComponent. Runs in Extract */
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
    /** Scratch vector for AddSkin. We keep this as a class member so that we dont reallocate the vector every tick */
    std::vector<VKNModelJointPose> poses;
    /** Scratch vector for AddSkin. We keep this as a class member so that we dont reallocate the vector every tick */
    std::vector<MATH::Matrix4> jointToModel;
};

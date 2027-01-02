#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

/**
 * Takes all entities with a model renderable and animator components and updates the progress of their current animation clip
 */
class AdvanceAnimatorsSystem : public System
{
public:
    /** @param world the world whose entities this system reads */
    explicit AdvanceAnimatorsSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    Query entities;
};

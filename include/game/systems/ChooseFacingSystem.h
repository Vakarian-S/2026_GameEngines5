#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

/**
 * Updates the current orientation target of entities with the Facing Component
 */
class ChooseFacingSystem : public System
{
public:
    /** @param world the world whose entities this system reads */
    explicit ChooseFacingSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    Query entities;
};



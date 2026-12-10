#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

/**
 * Moves each entity with a FigureEightPathComponent along its own figure-eight, based on the current tick.
 */
class MoveAlongFigureEightSystem : public System
{
public:
    /** @param world the world whose entities this system reads */
    explicit MoveAlongFigureEightSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    /** Entities with a TransformComponent and a FigureEightPathComponent */
    Query entities;
};

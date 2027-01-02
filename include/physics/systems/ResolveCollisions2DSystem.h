#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

/**
 * Grabs all the entities with 2d colliders on the scene and tries to push them out if they are colliding
 */
class ResolveCollisions2DSystem : public System
{
public:
    /** @param world the world whose entities this system reads */
    explicit ResolveCollisions2DSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    Query cones;
    Query circles;
    Query rectangles;
};



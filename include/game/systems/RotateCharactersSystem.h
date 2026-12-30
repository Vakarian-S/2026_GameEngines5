#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

/**
 * Rotates any characters with the facing components.
 * This reads the Facing component and rotates accordingly
 */
class RotateCharactersSystem : public System
{
public:
    /** @param world the world whose entities this system reads */
    explicit RotateCharactersSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    Query entities;
};



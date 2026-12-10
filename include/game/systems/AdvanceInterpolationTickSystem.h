#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

/**
 * @par Client Only
 * An update phase system that updates the interpolation clock by one frame.
 * Updates Replica Stats
 * @remarks @c DOCS::Netcode
 */
class AdvanceInterpolationTickSystem : public System
{
public:
    explicit AdvanceInterpolationTickSystem();

    void Run(const SystemContext& context) override;
};




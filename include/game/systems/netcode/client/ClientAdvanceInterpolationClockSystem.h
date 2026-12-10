#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

/**
 * @par Client Only
 * An update phase system that updates the interpolation clock by one frame.
 * Updates Replica Stats
 * @remarks @c DOCS::Netcode @c DOCS::SnapshotInterpolation
 */
class ClientAdvanceInterpolationClockSystem : public System
{
public:
    explicit ClientAdvanceInterpolationClockSystem();

    void Run(const SystemContext& context) override;
};




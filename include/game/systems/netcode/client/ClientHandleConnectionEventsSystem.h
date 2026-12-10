#pragma once

#include "ecs/System.h"

class World;

/**
 * @par Client Only
 * Reads the Connection events queue for this application's GNS Instance and handles accordingly:
 * - Connected Events send a RequestConnection Message to the server to make the server create the player entity.
 * - Closed or lost connections close the program as the server has been lost
 * @remarks @c DOCS::Netcode
 */
class ClientHandleConnectionEventsSystem : public System
{
public:
    /** @param world the world whose entities this system reads */
    explicit ClientHandleConnectionEventsSystem(World& world);

    void Run(const SystemContext& context) override;
};

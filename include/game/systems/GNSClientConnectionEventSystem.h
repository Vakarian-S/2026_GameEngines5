#pragma once
#include <vector>

#include "ecs/System.h"
#include "net/NetMessages.h"

class World;

/**
 * Client only.\n
 * Reads the Connection events queue for this application's GNS Instance and handles accordingly:
 * - Connected Events send a RequestConnection Message to the server to make the server create the player entity.
 * - Closed or lost connections close the program as the server has been lost
 */
class GNSClientConnectionEventSystem : public System
{
public:
    /** @param world the world whose entities this system reads */
    explicit GNSClientConnectionEventSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    /** Vector that stores the received Net messages 
     * We keep this as a class member so that we dont reallocate the vector every tick
     */
    std::vector<NET::ReceivedNetMessage> netMessages;
};

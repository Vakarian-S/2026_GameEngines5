#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

/**
 * @par Server Only
 * Every 60 ticks, prints one [Net] line per authorized connection, with ping, the share of inputs lost on
 * the way in, and the bytes in and out, then the total out to every client. Then prints one [Input] line
 * per player with the client ticks it skipped, and resets those counts. KB means 1,000 bytes
 * @remarks @c DOCS::Netcode
 */
class ServerPrintNetStatsSystem : public System
{
public:
    /** @param world the world whose connections and players ServerPrintNetStatsSystem reads */
    explicit ServerPrintNetStatsSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    /** Connections that get a [Net] line: a ConnectionComponent and an AuthorizedConnectionTag */
    Query connections;
    /** Players that get an [Input] line: entities with an InputTickComponent */
    Query players;
};
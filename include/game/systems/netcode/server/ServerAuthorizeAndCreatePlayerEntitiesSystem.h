#pragma once
#include <cstdint>
#include <vector>

#include "Vector.h"
#include "ecs/Entity.h"
#include "ecs/Query.h"
#include "ecs/System.h"
#include "game/Components.h"

class World;

/**
 * @par Server Only
 * Reads the RequestConnectionNetMessage Inbox and attempts to create the player entities
 * for each of the found connections, notifying the connecting and all other clients that a new
 * client has joined the server
 * @remarks @c DOCS::Netcode
 */
class ServerAuthorizeAndCreatePlayerEntitiesSystem : public System
{
public:
    /** @param world the world this system spawns players in
     * @param playerSpawn_ Position on where the joined player will spawn
     * @param playerGun_ GunComponent to give to created players */
    explicit ServerAuthorizeAndCreatePlayerEntitiesSystem(World& world, const MATH::Vec3& playerSpawn_,
                                                          const GunComponent& playerGun_);

    void Run(const SystemContext& context) override;

private:
    /** One connection that joined in this run, before its AuthorizedConnectionTag lands at playback */
    struct JoinedConnection
    {
        /** The connection entity */
        Entity entity;
        /** GNS's connection number, to send to it */
        std::uint32_t connection;
    };

    /** Connection Entities that are already authorized */
    Query authorizedConnections;
    /** Connections entities that joined in this run. But have not yet been authorized by this system */
    std::vector<JoinedConnection> joinedThisRun;
    /** Position where the players will spawn */
    MATH::Vec3 playerSpawn;
    /** Gun Component to give to the created player entities */
    GunComponent playerGun;
};

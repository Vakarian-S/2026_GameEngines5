#pragma once
#include <cstdint>

#include "ecs/CommandBuffer.h"
#include "ecs/Query.h"
#include "ecs/System.h"
#include "net/ServerSocket.h"

class World;

/**
 * @par Server Only
 * Reads the Connection events queue for this application's GNS Instance and handles accordingly:
 * - Connection requests are attempted to be accepted if there is enough space
 * - Closed or lost connections are closed on the server and notified to other clients. 
 * @remarks @c DOCS::Netcode
 */
class ServerHandleConnectionEventsSystem : public System
{
public:
    /**
     * @param world the world whose connection entities this system reads
     * @param maxPlayers the most connections the scene holds at once
     */
    ServerHandleConnectionEventsSystem(World& world, std::uint32_t maxPlayers);

    void Run(const SystemContext& context) override;

private:
    /** Entities with a connection component, which indicates they are Client Connections */
    Query connections;
    /** Entities owned by a connection, Such as a Player Entity, as it depends on a Connection Entity. */
    Query ownedByConnection;
    /** Entities with a connection component and an Authorized tag, they are Client Connections already in the game */
    Query authorizedConnections;
    /** The most connections entities the scene holds at once */
    std::uint32_t maxPlayers;
    /** Connections accepted in this run. To account for connections not caught by the connection query. */
    std::uint32_t acceptedThisRun = 0;

    /**
     * Closes a client's handle, queues the destruction of its connection entity and its player, and notifies other client connections
     * that a client has left
     * @param server the socket the client arrived on
     * @param commands where the destruction is queued
     * @param gnsConnectionHandle The GNS Handle for the connection that left
     * @param reason GNS's text for why it left
     */
    void Leave(NET::ServerSocket& server, CommandBuffer& commands, std::uint32_t gnsConnectionHandle, const char* reason);
};

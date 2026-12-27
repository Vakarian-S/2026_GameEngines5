#include "game/systems/netcode/server/ServerHandleConnectionEventsSystem.h"

#include <iostream>
#include <vector>

#include "ecs/CommandBuffer.h"
#include "ecs/SystemContext.h"
#include "game/Components.h"
#include "net/ConnectionEvents.h"
#include "net/NetMessages.h"
#include "net/ServerSocket.h"

ServerHandleConnectionEventsSystem::ServerHandleConnectionEventsSystem(World& world, const std::uint32_t maxPlayers_) :
    System("ServerHandleConnectionEvents", COMPONENTS::MaskOf<ConnectionComponent, OwningConnectionComponent>(),
           COMPONENTS::MaskOf<>()),
    connections(world, COMPONENTS::MaskOf<ConnectionComponent>()),
    ownedByConnection(world, COMPONENTS::MaskOf<OwningConnectionComponent>()),
    authorizedConnections(world, COMPONENTS::MaskOf<ConnectionComponent, AuthorizedConnectionTag>()),
    maxPlayers(maxPlayers_)
{
}

void ServerHandleConnectionEventsSystem::Run(const SystemContext& context)
{
    auto& [connectionEvents] = context.Get<NET::ConnectionEventQueue>();
    auto& serverSocket = context.Get<NET::ServerSocket>();
    acceptedThisRun = 0;

    for (const NET::ConnectionEvent& event : connectionEvents)
    {
        if (event.listenSocket != serverSocket.GetListenSocket()) continue;
        switch (event.state)
        {
        case NET::ConnectionState::Connecting:
            {
                /* =============== Check Server Capacity =============== */
                if (connections.Count() + acceptedThisRun >= maxPlayers)
                {
                    serverSocket.Close(event.gnsConnectionHandle, "Server full");
                    std::cout << "[Server] turned a client away: full\n";
                    break;
                }
                if (!serverSocket.Accept(event.gnsConnectionHandle))
                {
                    serverSocket.Close(event.gnsConnectionHandle, "accept failed");
                    break;
                }
                /* =============== Generate Connection Entity =============== */
                const Entity connectionEntity = context.commands.CreateEntity(ConnectionComponent{
                    event.gnsConnectionHandle
                });
                serverSocket.SetUserData(event.gnsConnectionHandle, ToBits(connectionEntity));
                ++acceptedThisRun;
                std::cout << "[Server] connection " << connectionEntity.index << ":" << connectionEntity.version <<
                    " connecting\n";
                break;
            }
        case NET::ConnectionState::ClosedByPeer:
        case NET::ConnectionState::ProblemDetectedLocally:
            Leave(serverSocket, context.commands, event.gnsConnectionHandle, event.endMessage.data());
            break;
        case NET::ConnectionState::None:
        case NET::ConnectionState::Connected:
        case NET::ConnectionState::Other:
            break;
        }
    }
    connectionEvents.clear();
}

void ServerHandleConnectionEventsSystem::Leave(NET::ServerSocket& server, CommandBuffer& commands,
                                     const std::uint32_t gnsConnectionHandle,
                                     const char* reason)
{
    /* Read now, not from the event: GNS copies user data into a callback when it queues it, maybe before we set it */
    const std::int64_t serverEntityAsBits = server.GetUserData(gnsConnectionHandle);
    /* GNS keeps the handle after the peer closes until we close it too */
    server.Close(gnsConnectionHandle, nullptr);
    if (serverEntityAsBits == -1) return;

    /* =============== Destroy Connection Entity =============== */
    const Entity goneConnectionEntity = FromBits(serverEntityAsBits);
    commands.DestroyEntity(goneConnectionEntity);

    /* =============== Collect player entities that referenced the destroyed connection entity =============== */
    std::vector<Entity> goneConnectionPlayers;
    ownedByConnection.ForEachChunk([&goneConnectionPlayers, goneConnectionEntity](ChunkView chunk)
    {
        const OwningConnectionComponent* owners = chunk.Column<OwningConnectionComponent>();
        const Entity* entities = chunk.Entities();
        for (std::uint32_t row = 0; row < chunk.Count(); ++row)
        {
            if (owners[row].connectionEntity.index == goneConnectionEntity.index && owners[row].connectionEntity.version ==
                goneConnectionEntity.version)
                goneConnectionPlayers.push_back(entities[row]);
        }
    });
    
    /* =============== Delete Entities that referenced the destroyed Entity =============== */
    for (const Entity player : goneConnectionPlayers)
    {
        commands.DestroyEntity(player);
        /* =============== Notify Authorized Clients that a Client left =============== */
        const std::vector<std::byte> left = NET::WriteNetMessage(NET::PlayerLeftNetMessage{
            {player.index, player.version}
        });
        authorizedConnections.ForEachChunk([&server, &left, gnsConnectionHandle](ChunkView chunk)
        {
            const ConnectionComponent* others = chunk.Column<ConnectionComponent>();
            for (std::uint32_t row = 0; row < chunk.Count(); ++row)
            {
                if (others[row].gnsConnectionHandle != gnsConnectionHandle) server.Send(
                    others[row].gnsConnectionHandle, left, NET::NetSendMode::Reliable);
            }
        });
    }
    std::cout << "[Server] connection " << goneConnectionEntity.index << ":" << goneConnectionEntity.version << " left (" << reason <<
        ")\n";
}

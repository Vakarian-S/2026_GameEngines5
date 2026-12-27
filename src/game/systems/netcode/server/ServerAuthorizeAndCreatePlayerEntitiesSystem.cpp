#include "game/systems/netcode/server/ServerAuthorizeAndCreatePlayerEntitiesSystem.h"

#include <algorithm>
#include <iostream>

#include "core/Components.h"
#include "ecs/CommandBuffer.h"
#include "ecs/SystemContext.h"
#include "ecs/World.h"
#include "game/Components.h"
#include "game/ReplicationComponents.h"
#include "net/NetMessageInbox.h"
#include "net/NetMessages.h"
#include "net/ServerSocket.h"
#include "physics/Components.h"

ServerAuthorizeAndCreatePlayerEntitiesSystem::ServerAuthorizeAndCreatePlayerEntitiesSystem(
    World& world, const MATH::Vec3& playerSpawn_, const GunComponent& playerGun_) :
    System("ServerAuthorizeAndCreatePlayerEntities", COMPONENTS::MaskOf<ConnectionComponent, AuthorizedConnectionTag>(),
           COMPONENTS::MaskOf<TransformComponent, PHYSICS::VelocityComponent, PlayerCommandComponent,
                              OwningConnectionComponent, AuthorizedConnectionTag, InputTickComponent, GunComponent>()),
    authorizedConnections(world, COMPONENTS::MaskOf<ConnectionComponent, AuthorizedConnectionTag>()),
    playerSpawn(playerSpawn_),
    playerGun(playerGun_)
{
}

void ServerAuthorizeAndCreatePlayerEntitiesSystem::Run(const SystemContext& context)
{
    auto& server = context.Get<NET::ServerSocket>();
    const auto& [inboxEntries] = context.Get<NET::NetMessageInbox<NET::RequestConnectionNetMessage>>();
    const World& world = context.world;
    joinedThisRun.clear();

    for (const auto& [userData, gnsConnectionHandle, message] : inboxEntries)
    {
        /* =============== Ignore Duplicate Connections =============== */
        const Entity serverConnectionEntity = FromBits(userData);
        const bool hasAuthorizedConnection = world.HasComponent<AuthorizedConnectionTag>(serverConnectionEntity);
        const bool hasJoinedThisFrame = std::ranges::any_of(joinedThisRun,
                                                            [serverConnectionEntity](const JoinedConnection& joined)
                                                            {
                                                                return joined.entity.index == serverConnectionEntity.
                                                                    index && joined.entity.version ==
                                                                    serverConnectionEntity.version;
                                                            });
        if (hasAuthorizedConnection || hasJoinedThisFrame)
        {
            std::cout << "[Server] dropped a message from connection " << serverConnectionEntity.index << ":" <<
                serverConnectionEntity.version << "\n";
            continue;
        }

        /* =============== Ignore Mismatched Protocols =============== */
        if (message.protocolVersion != NET::kProtocolVersion)
        {
            server.Close(gnsConnectionHandle, "wrong protocol version");
            /* After Close, GNS reports no leave, so the connection entity goes here */
            context.commands.DestroyEntity(serverConnectionEntity);
            continue;
        }

        /* =============== Create Client Player Entity =============== */
        const auto [index, version] = context.commands.CreateEntity(
            TransformComponent{.position = playerSpawn},
            PHYSICS::VelocityComponent{},
            PlayerCommandComponent{},
            OwningConnectionComponent{.connectionEntity = serverConnectionEntity},
            InputTickComponent{},
            ReplicatedComponent{.kind = ReplicatedKind::Player},
            playerGun
        );
        context.commands.AddComponent<AuthorizedConnectionTag>(serverConnectionEntity);

        /* =============== Notify client it has Joined =============== */
        const NET::ServerEntity connectedPlayerServerEntity{.index = index, .version = version};
        server.Send(gnsConnectionHandle, NET::WriteNetMessage(NET::WelcomeNetMessage{connectedPlayerServerEntity}),
                    NET::NetSendMode::Reliable);

        /* =============== Notify other clients a new client has joined =============== */
        const std::vector<std::byte> playerJoinedNetMessage = NET::WriteNetMessage(NET::PlayerJoinedNetMessage{
            connectedPlayerServerEntity
        });
        authorizedConnections.ForEachChunk([&server, &playerJoinedNetMessage](ChunkView chunk)
        {
            const ConnectionComponent* others = chunk.Column<ConnectionComponent>();
            for (std::uint32_t row = 0; row < chunk.Count(); ++row)
                server.Send(
                    others[row].gnsConnectionHandle, playerJoinedNetMessage, NET::NetSendMode::Reliable);
        });
        /* =============== Notify clients joining this frame that a new client has joined =============== */
        for (const auto& [entity, connection] : joinedThisRun)
            server.Send(
                connection, playerJoinedNetMessage, NET::NetSendMode::Reliable);
        joinedThisRun.push_back({serverConnectionEntity, gnsConnectionHandle});

        std::cout << "[Server] connection " << serverConnectionEntity.index << ":" << serverConnectionEntity.version <<
            " joined as player "
            << index << ":" << version << "\n";
    }
}

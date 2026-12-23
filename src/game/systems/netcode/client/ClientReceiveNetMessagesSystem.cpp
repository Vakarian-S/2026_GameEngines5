#include "game/systems/netcode/client/ClientReceiveNetMessagesSystem.h"

#include <iostream>
#include <optional>

#include "ecs/SystemContext.h"
#include "net/ClientConnection.h"
#include "net/LocalPlayerServerEntity.h"
#include "net/NetMessageInbox.h"

ClientReceiveNetMessagesSystem::ClientReceiveNetMessagesSystem() :
    System("ClientReceiveNetMessages", COMPONENTS::MaskOf<>(), COMPONENTS::MaskOf<>())
{
}

void ClientReceiveNetMessagesSystem::Run(const SystemContext& context)
{
    auto& clientConnection = context.Get<NET::ClientConnection>();
    auto& [snapshotInbox] = context.Get<NET::NetMessageInbox<NET::SnapshotNetMessage>>();
    snapshotInbox.clear();
    netMessages.clear();
    clientConnection.Receive(netMessages);
    for (const NET::ReceivedNetMessage& message : netMessages)
    {
        const std::optional<NET::NetMessageType> type = NET::PeekMessageType(message.bytes);
        if (!type.has_value())
        {
            std::cout << "[Client] dropped a message from server\n";
            continue;
        }
        switch (*type)
        {
        case NET::NetMessageType::Snapshot:
            if (std::optional<NET::SnapshotNetMessage> snapshotNetMessage = NET::ReadNetMessage<
                NET::SnapshotNetMessage>(message.bytes))
            {
                snapshotInbox.push_back({
                    0, clientConnection.GetServerConnectionHandle(), std::move(*snapshotNetMessage)
                });
                continue;
            }
            break;
        case NET::NetMessageType::Welcome:
            if (std::optional<NET::WelcomeNetMessage> welcomeNetMessage = NET::ReadNetMessage<
                NET::WelcomeNetMessage>(message.bytes))
            {
                context.world.GetResources().Set<NET::LocalPlayerServerEntity>({
                    .serverEntity = {
                        .index = welcomeNetMessage->player.index,
                        .version = welcomeNetMessage->player.version
                    }
                });
                continue;
            }
            break;
        case NET::NetMessageType::PlayerJoined:
            continue;
        case NET::NetMessageType::PlayerLeft:
            continue;
        case NET::NetMessageType::RequestConnection:
        case NET::NetMessageType::Input:
            break;
        }
        std::cout << "[Client] dropped a message from server\n";
    }
}

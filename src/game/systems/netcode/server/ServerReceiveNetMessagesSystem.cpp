#include "game/systems/netcode/server/ServerReceiveNetMessagesSystem.h"

#include <iostream>
#include <optional>

#include "ecs/SystemContext.h"
#include "ecs/World.h"
#include "net/NetMessageInbox.h"
#include "net/NetMessages.h"
#include "net/ServerSocket.h"

ServerReceiveNetMessagesSystem::ServerReceiveNetMessagesSystem() :
    System("ServerReceiveNetMessages", COMPONENTS::MaskOf<>(), COMPONENTS::MaskOf<>())
{
}

void ServerReceiveNetMessagesSystem::Run(const SystemContext& context)
{
    const NET::ServerSocket& serverSocket = context.Get<NET::ServerSocket>();
    auto& [requestConnectionInboxEntries] =
        context.Get<NET::NetMessageInbox<NET::RequestConnectionNetMessage>>();
    auto& [inputNetInboxEntries] =
        context.Get<NET::NetMessageInbox<NET::InputNetMessage>>();
    const World& world = context.world;

    /* Cleared here, not by the readers, so a disabled reader never sees last tick's messages */
    requestConnectionInboxEntries.clear();
    inputNetInboxEntries.clear();
    netMessages.clear();
    serverSocket.Receive(netMessages);

    for (const auto& [gnsConnectionHandle, bytes, userData] : netMessages)
    {
        const Entity sender = FromBits(userData);
        /* Also drops a message from a client whose leave was queued this tick */
        if (!world.DoesEntityExist(sender)) continue;

        const std::optional<NET::NetMessageType> type = NET::PeekMessageType(bytes);
        if (!type.has_value())
        {
            std::cout << "[Server] dropped a message from connection " << sender.index << ":" << sender.version << "\n";
            continue;
        }

        switch (type.value())
        {
        case NET::NetMessageType::RequestConnection:
            if (const std::optional<NET::RequestConnectionNetMessage> requestConnection = NET::ReadNetMessage<
                NET::RequestConnectionNetMessage>(bytes))
            {
                requestConnectionInboxEntries.push_back({userData, gnsConnectionHandle, *requestConnection});
                continue;
            }
            break;
        case NET::NetMessageType::Input:
            if (const std::optional<NET::InputNetMessage> input = NET::ReadNetMessage<
                NET::InputNetMessage>(bytes))
            {
                inputNetInboxEntries.push_back({userData, gnsConnectionHandle, *input});
                continue;
            }
            break;
        case NET::NetMessageType::Snapshot:
        case NET::NetMessageType::Welcome:
        case NET::NetMessageType::PlayerJoined:
        case NET::NetMessageType::PlayerLeft:
            break;
        }
        std::cout << "[Server] dropped a message from connection " << sender.index << ":" << sender.version << "\n";
    }
}

#include "game/systems/GNSClientConnectionEventSystem.h"

#include <iostream>
#include <stdexcept>
#include <string>

#include "ecs/SystemContext.h"
#include "net/ClientConnection.h"
#include "net/ConnectionEvents.h"
#include "net/NetMessages.h"

GNSClientConnectionEventSystem::GNSClientConnectionEventSystem(World&) :
    System("GNSClientConnectionEvent", COMPONENTS::MaskOf<>(), COMPONENTS::MaskOf<>())
{
}
void GNSClientConnectionEventSystem::Run(const SystemContext& context)
{
    auto& [connectionEvents] = context.Get<NET::ConnectionEventQueue>();
    auto& clientConnection = context.Get<NET::ClientConnection>();

    for (const NET::ConnectionEvent& event : connectionEvents)
    {
        if (event.gnsConnectionHandle != clientConnection.GetServerConnectionHandle()) continue;
        if (event.state == NET::ConnectionState::Connected)
        {
            std::cout << "[Client] connected, sending Hello\n";
            clientConnection.Send(NET::WriteNetMessage(NET::RequestConnectionNetMessage{NET::kProtocolVersion}), NET::NetSendMode::Reliable);
        }
        else if (event.state == NET::ConnectionState::ClosedByPeer ||
                 event.state == NET::ConnectionState::ProblemDetectedLocally)
        {
            throw std::runtime_error(std::string("lost the server: ") + event.endMessage.data());
        }
    }
    connectionEvents.clear();

    netMessages.clear();
    clientConnection.Receive(netMessages);
    for (const NET::ReceivedNetMessage& message : netMessages)
    {
        const std::optional<NET::NetMessageType> type = NET::PeekMessageType(message.bytes);
        if (!type) continue;
        switch (*type)
        {
        case NET::NetMessageType::Welcome:
            if (const auto welcome = NET::ReadWelcomeNetMessage(message.bytes))
                std::cout << "[Client] welcome: player " << welcome->player.index << ":" << welcome->player.version << "\n";
            break;
        case NET::NetMessageType::PlayerJoined:
            if (const auto joined = NET::ReadPlayerJoinedNetMessage(message.bytes))
                std::cout << "[Client] player " << joined->player.index << ":" << joined->player.version << " joined\n";
            break;
        case NET::NetMessageType::PlayerLeft:
            if (const auto left = NET::ReadPlayerLeftNetMessage(message.bytes))
                std::cout << "[Client] player " << left->player.index << ":" << left->player.version << " left\n";
            break;
        case NET::NetMessageType::RequestConnection:
            break;
        }
    }
}

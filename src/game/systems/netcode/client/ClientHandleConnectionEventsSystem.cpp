#include "game/systems/netcode/client/ClientHandleConnectionEventsSystem.h"

#include <iostream>
#include <stdexcept>
#include <string>

#include "ecs/SystemContext.h"
#include "net/ClientConnection.h"
#include "net/ConnectionEvents.h"
#include "net/NetMessages.h"

ClientHandleConnectionEventsSystem::ClientHandleConnectionEventsSystem(World&) :
    System("ClientHandleConnectionEvents", COMPONENTS::MaskOf<>(), COMPONENTS::MaskOf<>())
{
}
void ClientHandleConnectionEventsSystem::Run(const SystemContext& context)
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
}

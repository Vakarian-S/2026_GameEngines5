#include "game/systems/ServerNetMessageReceiveSystem.h"

#include <iostream>
#include <optional>

#include "ecs/SystemContext.h"
#include "ecs/World.h"
#include "net/NetMessageInbox.h"
#include "net/NetMessages.h"
#include "net/ServerSocket.h"

ServerNetMessageReceiveSystem::ServerNetMessageReceiveSystem() :
    System("ServerNetMessageReceive", COMPONENTS::MaskOf<>(), COMPONENTS::MaskOf<>())
{
}

void ServerNetMessageReceiveSystem::Run(const SystemContext& context)
{
    const NET::ServerSocket& serverSocket = context.Get<NET::ServerSocket>();
    auto& [inboxEntries] =
        context.Get<NET::NetMessageInbox<NET::RequestConnectionNetMessage>>();
    const World& world = context.world;

    /* Cleared here, not by the readers, so a disabled reader never sees last tick's messages */
    inboxEntries.clear();
    netMessages.clear();
    serverSocket.Receive(netMessages);

    for (const auto& [gnsConnectionHandle, bytes, userData] : netMessages)
    {
        const Entity sender = FromBits(userData);
        /* Also drops a message from a client whose leave was queued this tick */
        if (!world.DoesEntityExist(sender)) continue;

        const std::optional<NET::NetMessageType> type = NET::PeekMessageType(bytes);
        if (type == NET::NetMessageType::RequestConnection)
        {
            if (const std::optional<NET::RequestConnectionNetMessage> hello = NET::ReadNetMessage<
                NET::RequestConnectionNetMessage>(bytes))
            {
                inboxEntries.push_back({userData, gnsConnectionHandle, *hello});
                continue;
            }
        }
        std::cout << "[Server] dropped a message from connection " << sender.index << ":" << sender.version << "\n";
    }
}

#include "game/systems/netcode/client/ClientSendInputSystem.h"

#include "core/InputState.h"
#include "core/time/FixedTickCount.h"
#include "ecs/SystemContext.h"
#include "game/HeldActions.h"
#include "net/ClientConnection.h"

ClientSendInputSystem::ClientSendInputSystem() :
    System("ClientSendInput", 0, 0)
{
}

void ClientSendInputSystem::Run(const SystemContext& context)
{
    NET::ClientConnection& clientConnection = context.Get<NET::ClientConnection>();
    const std::uint8_t heldActions = HeldActionsFromInput(context.Get<InputState>());
    /* The client's own clock. The server compares it only with this client's earlier inputs */
    const auto tick = static_cast<std::uint32_t>(context.Get<FixedTickCount>().ticks);
    clientConnection.Send(NET::WriteNetMessage(NET::InputNetMessage{.tick = tick, .heldActions = heldActions}),
                          NET::NetSendMode::Unreliable);
}

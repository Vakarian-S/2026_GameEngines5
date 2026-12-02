#include "game/systems/SendInputNetMessageSystem.h"

#include "core/InputState.h"
#include "ecs/SystemContext.h"
#include "game/HeldActions.h"
#include "net/ClientConnection.h"

SendInputNetMessageSystem::SendInputNetMessageSystem() :
    System("SendInputNetMessage", 0, 0)
{
}

void SendInputNetMessageSystem::Run(const SystemContext& context)
{
    NET::ClientConnection& clientConnection = context.Get<NET::ClientConnection>();
    const InputState& inputState = context.Get<InputState>();
    const std::uint8_t heldActions = HeldActionsFromInput(inputState);

    clientConnection.Send(
        NET::WriteNetMessage(NET::InputNetMessage{.sequence = nextSequence, .heldActions = heldActions}),
        NET::NetSendMode::Unreliable
    );
    nextSequence++;
}

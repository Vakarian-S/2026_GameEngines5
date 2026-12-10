#pragma once
#include <vector>

#include "ecs/System.h"
#include "net/NetMessages.h"

/**
 * @par Client Only
 * Gets the current ClientConnection from the context and calls its `Receive` Function. Then sorts
 * all the received messages and stores them on their corresponding inboxes.
 * @remarks @c DOCS::Netcode
 */
class ClientReceiveNetMessagesSystem : public System
{
public:
    explicit ClientReceiveNetMessagesSystem();

    void Run(const SystemContext& context) override;

private:
    /** Vector that stores the received Net messages 
     * We keep this as a class member so that we dont reallocate the vector every tick
     */
    std::vector<NET::ReceivedNetMessage> netMessages;
};

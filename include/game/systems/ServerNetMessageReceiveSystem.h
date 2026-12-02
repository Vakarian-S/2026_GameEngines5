#pragma once
#include <vector>

#include "ecs/System.h"
#include "net/NetMessages.h"

class World;

/**
 * Server only \n Gets the current ServerSocket from the context and calls its `Receive` Function. Then sorts
 * all the received messages and stores them on their corresponding inboxes.
 */
class ServerNetMessageReceiveSystem : public System
{
public:
    explicit ServerNetMessageReceiveSystem();

    void Run(const SystemContext& context) override;

private:
    /** Vector that stores the received Net messages 
     * We keep this as a class member so that we dont reallocate the vector every tick
     */
    std::vector<NET::ReceivedNetMessage> netMessages;
};

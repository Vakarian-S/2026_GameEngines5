#pragma once
#include "ecs/System.h"

class World;

/**
 * Client only \n
 * Reads the current input state and sends the currently held actions to the server
 */
class SendInputNetMessageSystem : public System
{
public:
    SendInputNetMessageSystem();

    void Run(const SystemContext& context) override;
};

#pragma once
#include "ecs/System.h"

class World;

/**
 * @par Client Only
 * Reads the current input state and sends the currently held actions to the server
 * @remarks @c DOCS::Netcode
 */
class ClientSendInputSystem : public System
{
public:
    ClientSendInputSystem();

    void Run(const SystemContext& context) override;
};

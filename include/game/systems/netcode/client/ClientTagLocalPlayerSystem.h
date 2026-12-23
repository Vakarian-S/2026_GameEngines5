#pragma once
#include "ecs/System.h"

/**
 * Client only \n Looks up for the player entity replicas in the client and 
 * tags them as a local player with its corresponding tag
 * @remarks @c DOCS::Netcode
 */
class ClientTagLocalPlayerSystem : public System
{
public:
    explicit ClientTagLocalPlayerSystem();

    void Run(const SystemContext& context) override;
};



#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

/**
 * @par Server Only
 * Writes each network player's PlayerCommandComponent from the newest InputNetMessage its own client sent.
 * Drops inputs that are not newer than the last one applied. A player with no new input keeps its last command
 * @remarks @c DOCS::Netcode
 */
class ServerApplyInputSystem : public System
{
public:
    /** @param world the world whose network players this system drives */
    explicit ServerApplyInputSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    /** Every network player: an owning connection, a command, and the last applied input tick */
    Query networkPlayers;
};
#pragma once
#include "ecs/Query.h"
#include "ecs/System.h"

class World;

/**
 * Server only \n
 * Writes each network player's PlayerCommandComponent from the newest InputNetMessage its own client sent.
 * Drops inputs that are not newer than the last one applied. A player with no new input keeps its last command
 */
class PlayerCommandFromClientSystem : public System
{
public:
    /** @param world the world whose network players this system drives */
    explicit PlayerCommandFromClientSystem(World& world);

    void Run(const SystemContext& context) override;

private:
    /** Every network player: an owning connection, a command, and the last applied input sequence */
    Query networkPlayers;
};
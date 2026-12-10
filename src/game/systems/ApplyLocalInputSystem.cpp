#include "game/systems/ApplyLocalInputSystem.h"

#include "core/InputState.h"
#include "ecs/ChunkView.h"
#include "ecs/SystemContext.h"
#include "game/HeldActions.h"
#include "game/PlayerCommand.h"

ApplyLocalInputSystem::ApplyLocalInputSystem(World& world) :
    System("ApplyLocalInput", 0, COMPONENTS::MaskOf<PlayerCommandComponent>()),
    localPlayers(world, COMPONENTS::MaskOf<PlayerCommandComponent, LocalPlayerTag>())
{
}

void ApplyLocalInputSystem::Run(const SystemContext& context)
{
    const InputState& input = context.Get<InputState>();
    const PlayerCommandComponent command = CommandFromHeldActions(HeldActionsFromInput(input));
    localPlayers.ForEachChunk([&](ChunkView chunk)
    {
        PlayerCommandComponent* commands = chunk.Column<PlayerCommandComponent>();
        const uint32_t rows = chunk.Count();
        for (uint32_t row = 0; row < rows; ++row)
        {
            commands[row] = command;
        }
    });
}

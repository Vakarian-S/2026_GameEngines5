#include "game/systems/netcode/server/ServerApplyInputSystem.h"

#include <cstdint>
#include <algorithm>
#include <iostream>

#include "ecs/ChunkView.h"
#include "ecs/SystemContext.h"
#include "game/Components.h"
#include "game/PlayerCommand.h"
#include "net/NetMessageInbox.h"
#include "net/NetMessages.h"
#include "net/Tick.h"

namespace
{
    /** True when two entities name the same slot and the same version */
    bool IsSameEntity(const Entity a, const Entity b)
    {
        return a.index == b.index && a.version == b.version;
    }

    /** True when two move directions differ on the ground plane, the only axes a command uses */
    bool HasMoveChanged(const MATH::Vec3& before, const MATH::Vec3& after)
    {
        return before.x != after.x || before.z != after.z;
    }
}

ServerApplyInputSystem::ServerApplyInputSystem(World& world) :
    System("ServerApplyInput",
           COMPONENTS::MaskOf<OwningConnectionComponent, InputTickComponent>(),
           COMPONENTS::MaskOf<PlayerCommandComponent, InputTickComponent>()),
    networkPlayers(
        world, COMPONENTS::MaskOf<OwningConnectionComponent, PlayerCommandComponent, InputTickComponent>())
{
}

void ServerApplyInputSystem::Run(const SystemContext& context)
{
    const auto& [inboxEntries] = context.Get<NET::NetMessageInbox<NET::InputNetMessage>>();
    if (inboxEntries.empty()) return;

    networkPlayers.ForEachChunk([&inboxEntries](ChunkView chunk)
    {
        const Entity* players = chunk.Entities();
        const OwningConnectionComponent* owners = chunk.Column<OwningConnectionComponent>();
        PlayerCommandComponent* commands = chunk.Column<PlayerCommandComponent>();
        InputTickComponent* inputTicks = chunk.Column<InputTickComponent>();
        const uint32_t rows = chunk.Count();
        for (uint32_t row = 0; row < rows; ++row)
        {
            /* =============== Get the newest input net message if available =============== */
            const NET::InputNetMessage* newest = nullptr;
            for (const auto& entry : inboxEntries)
            {
                if (!IsSameEntity(FromBits(entry.userData), owners[row].connectionEntity)) continue;
                if (!NET::IsNewerTick(entry.message.tick, inputTicks[row].lastAppliedTick)) continue;
                if (newest == nullptr || NET::IsNewerTick(entry.message.tick, newest->tick)) newest = &entry.message;
            }
            if (newest == nullptr) continue;
            /* =============== Mark the tick on the component and execute the command =============== */
            /* Unsigned subtraction keeps the gap right across the u32 wrap. A new player has no gap to count */
            if (inputTicks[row].lastAppliedTick != 0)
            {
                const std::uint32_t skipped = newest->tick - inputTicks[row].lastAppliedTick - 1;
                inputTicks[row].missedTicks += skipped;
                inputTicks[row].longestMissRun = std::max(inputTicks[row].longestMissRun, skipped);
            }
            inputTicks[row].lastAppliedTick = newest->tick;
            const PlayerCommandComponent command = CommandFromHeldActions(newest->heldActions);
            if (HasMoveChanged(commands[row].moveDirection, command.moveDirection))
            {
                std::cout << "[Server] player " << players[row].index << ":" << players[row].version
                    << " moves (" << command.moveDirection.x << ", " << command.moveDirection.z << ")\n";
            }
            commands[row] = command;
        }
    });
}

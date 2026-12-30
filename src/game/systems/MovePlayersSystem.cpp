#include "game/systems/MovePlayersSystem.h"

#include "game/Components.h"
#include "physics/Components.h"

namespace
{
    /* =============== Constants =============== */
    constexpr float kBackwardsSpeed = 0.75f;
}


MovePlayersSystem::MovePlayersSystem(World& world, const float speed_) :
    System("MovePlayers", COMPONENTS::MaskOf<PlayerCommandComponent, FacingComponent>(),
           COMPONENTS::MaskOf<PHYSICS::VelocityComponent>()),
    entities(world, COMPONENTS::MaskOf<PlayerCommandComponent, PHYSICS::VelocityComponent>()),
    speed(speed_)
{
}

void MovePlayersSystem::Run(const SystemContext& context)
{
    entities.ForEachChunk([this](ChunkView chunk)
    {
        PHYSICS::VelocityComponent* velocities = chunk.Column<PHYSICS::VelocityComponent>();
        const PlayerCommandComponent* playerCommands = chunk.Column<PlayerCommandComponent>();
        const FacingComponent* facingComponents = chunk.TryColumn<FacingComponent>();
        const uint32_t rows = chunk.Count();
        for (uint32_t row = 0; row < rows; ++row)
        {
            velocities[row].metresPerSecond = playerCommands[row].moveDirection * speed;
            if (facingComponents != nullptr && facingComponents[row].isWalkingBackwards) 
                velocities[row].metresPerSecond *= kBackwardsSpeed;
        }
    });
}

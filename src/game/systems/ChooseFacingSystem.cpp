#include "game/systems/ChooseFacingSystem.h"

#include "core/Components.h"
#include "game/Components.h"
#include "math/VectorMath.h"

#include <cmath>

namespace
{
    /* =============== Constants =============== */
    /** The radians in front of the aim that are considered as walking forward */
    constexpr float kForwardRadians = 80 * MATH::kDegreesToRadians;
    /** The radians behind of the aim that are considered as walking backwards */
    constexpr float kBackwardRadians = 105 * MATH::kDegreesToRadians;
}

ChooseFacingSystem::ChooseFacingSystem(World& world) :
    System("ChooseFacing", COMPONENTS::MaskOf<FacingComponent, PlayerCommandComponent>(),
           COMPONENTS::MaskOf<FacingComponent>()),
    entities(world, COMPONENTS::MaskOf<PlayerCommandComponent, FacingComponent>())
{
}

void ChooseFacingSystem::Run(const SystemContext& context)
{
    float forwardWalkingCosine = cos(kForwardRadians);
    float backwardWalkingCosine = cos(kBackwardRadians);
    entities.ForEachChunk([forwardWalkingCosine, backwardWalkingCosine](ChunkView chunk)
    {
        FacingComponent* facingComponents = chunk.Column<FacingComponent>();
        const PlayerCommandComponent* playerCommands = chunk.Column<PlayerCommandComponent>();
        const uint32_t rows = chunk.Count();
        for (uint32_t row = 0; row < rows; ++row)
        {
            if (MATH::VMath::mag(playerCommands[row].aimDirection) > kVerySmall)
            {
                facingComponents[row].targetDirection = playerCommands[row].aimDirection;
            }
            else if (MATH::VMath::mag(playerCommands[row].moveDirection) > kVerySmall)
            {
                facingComponents[row].targetDirection = playerCommands[row].moveDirection;
            }

            if (MATH::VMath::mag(playerCommands[row].moveDirection) < kVerySmall)
            {
                facingComponents[row].isWalkingBackwards = false;
            }
            else
            {
                MATH::Vec3 walkingDirection = MATH::VMath::normalize(playerCommands[row].moveDirection);
                const float directionAlignment = MATH::Dot(walkingDirection, facingComponents[row].targetDirection);
                if (directionAlignment > forwardWalkingCosine)
                    facingComponents[row].isWalkingBackwards =
                        false;
                else if (directionAlignment < backwardWalkingCosine)
                    facingComponents[row].isWalkingBackwards
                        = true;
            }
        }
    });
}

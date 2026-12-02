#include "game/PlayerCommand.h"

#include "net/NetMessages.h"

PlayerCommandComponent CommandFromHeldActions(const std::uint8_t heldActions)
{
    /* W is up the screen, which is -Z from the overhead camera. Opposite keys cancel */
    MATH::Vec3 direction(0.0f, 0.0f, 0.0f);
    if (heldActions & NET::kInputMoveUp) direction.z -= 1.0f;
    if (heldActions & NET::kInputMoveDown) direction.z += 1.0f;
    if (heldActions & NET::kInputMoveLeft) direction.x -= 1.0f;
    if (heldActions & NET::kInputMoveRight) direction.x += 1.0f;
    MATH::Vec3 aimDirection(0.0f, 0.0f, 0.0f);
    if (heldActions & NET::kInputAimUp) aimDirection.z -= 1.0f;
    if (heldActions & NET::kInputAimDown) aimDirection.z += 1.0f;
    if (heldActions & NET::kInputAimLeft) aimDirection.x -= 1.0f;
    if (heldActions & NET::kInputAimRight) aimDirection.x += 1.0f;

    if (direction.x != 0.0f || direction.z != 0.0f) direction = MATH::VMath::normalize(direction);
    if (aimDirection.x != 0.0f || aimDirection.z != 0.0f) aimDirection = MATH::VMath::normalize(aimDirection);

    return {
        .moveDirection = direction, .aimDirection = aimDirection
    };
}

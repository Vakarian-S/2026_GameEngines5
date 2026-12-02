#include "game/HeldActions.h"

#include <SDL3/SDL_scancode.h>

#include "core/InputState.h"
#include "net/NetMessages.h"

std::uint8_t HeldActionsFromInput(const InputState& input)
{
    std::uint8_t heldActions = 0;
    if (input.Held(SDL_SCANCODE_W)) heldActions |= NET::kInputMoveUp;
    if (input.Held(SDL_SCANCODE_S)) heldActions |= NET::kInputMoveDown;
    if (input.Held(SDL_SCANCODE_A)) heldActions |= NET::kInputMoveLeft;
    if (input.Held(SDL_SCANCODE_D)) heldActions |= NET::kInputMoveRight;
    if (input.Held(SDL_SCANCODE_UP)) heldActions |= NET::kInputAimUp;
    if (input.Held(SDL_SCANCODE_DOWN)) heldActions |= NET::kInputAimDown;
    if (input.Held(SDL_SCANCODE_LEFT)) heldActions |= NET::kInputAimLeft;
    if (input.Held(SDL_SCANCODE_RIGHT)) heldActions |= NET::kInputAimRight;
    return heldActions;
}

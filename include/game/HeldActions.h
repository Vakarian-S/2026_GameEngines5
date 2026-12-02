#pragma once
#include <cstdint>

struct InputState;

/**
 * Creates a HeldActions 8 bit int by reading the SDL inputs for WASD and Arrow Keys
 * @param input Input State to read
 * @return 8 Bit int containing the held keys
 */
std::uint8_t HeldActionsFromInput(const InputState& input);

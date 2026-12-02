#pragma once
#include "game/Components.h"

/**
 * Reads the current held actions int and returns a PlayerCommandComponent with the resulting commands based on said input
 * @param heldActions 8 bit Int containing the held actions
 * @return PlayerCommandComponent with the calculating commands
 */
PlayerCommandComponent CommandFromHeldActions(std::uint8_t heldActions);

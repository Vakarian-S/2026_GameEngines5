#pragma once
#include "ecs/System.h"

/**
 * @par Client Only
 * Prints the [Net] line once a second: ping, the share of snapshots lost on the way in, the bytes in
 * and out, and the snapshots dropped as too old. KB means 1,000 bytes
 * @remarks @c DOCS::Netcode
 */
class ClientPrintConnectionStatsSystem : public System
{
public:
    ClientPrintConnectionStatsSystem();

    void Run(const SystemContext& context) override;

private:
    /** Seconds since ClientPrintConnectionStatsSystem last ended a one-second window */
    float secondsSincePrint = 0.0f;
};

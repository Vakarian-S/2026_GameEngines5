#pragma once
#include <cstdint>
#include <limits>

/**
 * @par Client Only
 * Struct resource that holds the stats recorded by the replication system over the last second
 * @remarks @c DOCS::Resource @c DOCS::Netcode
 */
struct ClientReplicationStats
{
    /** Slowest clock rate this second. */
    float rateMin = std::numeric_limits<float>::max();
    /** Fastest clock rate this second. */
    float rateMax = 0.0f;
    /** Times the clock jumped back behind the newest snapshot this second */
    std::uint32_t resets = 0;
    /** Replica frames drawn between two samples */
    std::uint32_t interpolated = 0;
    /** Replica frames extrapolated past the newest sample */
    std::uint32_t extrapolated = 0;
    /** Replica frames frozen because no sample was ahead and extrapolation was not allowed. */
    std::uint32_t held = 0;
    /** Whether the replicas drew interpolated this second, from Ctrl+I */
    bool isSnapshotInterpolationEnabled = true;
    /** Frames with no new server tick. Raw drawing freezes on these */
    std::uint32_t rawFrozen = 0;
    /** Frames with more than one new snapshot. Raw drawing jumps a step on these */
    std::uint32_t rawSkipped = 0;
    /** Frames added up in delaySum */
    std::uint32_t frames = 0;
    /** Sum over the frames of the delay from the interpolated tick to the newest server tick, in server ticks */
    float delaySum = 0.f;
    /** Seconds since the last print */
    float secondsSincePrint;
};

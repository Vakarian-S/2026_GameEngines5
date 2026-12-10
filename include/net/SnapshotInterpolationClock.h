#pragma once
#include <cstdint>

#include "net/Tick.h"

namespace NET
{
    /**
     * @par Client Only
     * Whether Networked clients use snapshot interpolation for rendering replicated entities or not
     * @remarks @c DOCS::Resource @c DOCS::Netcode @c DOCS::SnapshotInterpolation
     */
    struct SnapshotInterpolationEnabled
    {
        bool on = true;
    };

    /**
     * @par Client Only
     * A point in the Client's Interpolated timeline, where the client draws the replicated entities
     * @attention Runs behind the newest snapshot to have enough snapshots to blend
     * @remarks @c DOCS::Resource @c DOCS::Netcode @c DOCS::SnapshotInterpolation
     */
    struct SnapshotInterpolationClock
    {
        /** The current interpolated tick (integral part). Always behind the newest server tick by about kInterpolationDelayTicks */
        std::uint32_t interpolatedTick = 0;
        /** The fractional part of the tick (XXX.fraction). Always in between [0.0, 1.0) */
        float fraction = 0.0f;
        /** Running average of the error between the gap to the newest server tick and @c kInterpolationDelayTicks.
         * Positive means it is too far behind and must speed up; negative means too close and must slow down */
        float averageError = 0.0f;
        /** The newest server tick this clock checked, when it changes it means the clock has to be updated to match */
        std::uint32_t lastCheckedServerTick = 0;
        /** False until the first snapshot arrives and places the clock */
        bool started = false;
    };

    /**
     * How many server ticks the interpolation tick stays behind the newest snapshot: 5 ticks, 83 ms at 60 Hz.
     * Enough that two lost snapshots in a row still leave one ahead to blend toward
     */
    inline constexpr std::uint32_t kInterpolationDelayTicks = 5;

    /** What one @c AdvanceInterpolationTick call did, for the client's stats line */
    struct InterpolationClockStep
    {
        /** Speed the clock moved at this frame. 1 is the server's own speed, below 1 slower, above 1 faster */
        float rate;
        /** True when the clock was too far off to steer, and jumped straight back behind the newest snapshot */
        bool reset;
    };

    /**
     * Moves the interpolation tick forward by one frame. It speeds up or slows down a little so it stays
     * @c kInterpolationDelayTicks behind the newest snapshot, even when snapshots arrive unevenly
     * @param clock the client's interpolation tick
     * @param maxSnapshotTick the highest server tick received so far
     * @param deltaServerTicks the frame's length counted in server ticks: the frame's seconds divided by one tick's seconds
     * @attention The @c SnapshotInterpolationClock gets mutated by this function
     * @return the speed used and whether the clock jumped
     */
    InterpolationClockStep AdvanceInterpolationTick(SnapshotInterpolationClock& clock,
                                                    const MaxSnapshotTick& maxSnapshotTick,
                                                    float deltaServerTicks);
}

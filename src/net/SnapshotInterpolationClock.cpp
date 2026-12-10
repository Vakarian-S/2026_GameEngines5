#include "net/SnapshotInterpolationClock.h"

#include <algorithm>
#include <cmath>

namespace
{
    /**
    * How far off the clock may be, in server ticks, before it stops changing speed and jumps straight back into place.
    * This happens after a long freeze, on the client or on the network
    */
    constexpr float kResetTicks = 30.0f;
    /** Slowest speed rate the clock may run. Since its time it has to always be > 0 */
    constexpr float kRateMin = 0.85f;
    /** Fastest speed rate the clock may run */
    constexpr float kRateMax = 1.1f;
    /**
    * How much each new error measurement counts toward averageError. At 0.1, the new error counts 10%
    * and the current averageError keeps 90%, so one late snapshot barely changes the clock's speed
    */
    constexpr float kErrorWeight = 0.1f;
    /**
    * How strongly averageError changes the clock's speed: rate = 1 + 0.05 × averageError.
    * When averageError is 2 ticks, the clock runs at 1.1, which is 10% faster, until it catches up
    */
    constexpr float kRateGain = 0.05f;

    /**
     * Places the clock exactly @c kInterpolationDelayTicks behind the newest server tick, with no error left
     * @param clock Interpolation Tick Clock
     * @param newestServerTick tick received
     */
    void PlaceBehindNewest(NET::SnapshotInterpolationClock& clock, const std::uint32_t newestServerTick)
    {
        clock.interpolatedTick = newestServerTick - NET::kInterpolationDelayTicks;
        clock.fraction = 0.0f;
        clock.averageError = 0.0f;
        /* The clock sits exactly on the delay, so this snapshot needs no measuring */
        clock.lastCheckedServerTick = newestServerTick;
        clock.started = true;
    }
}

NET::InterpolationClockStep NET::AdvanceInterpolationTick(SnapshotInterpolationClock& clock,
                                                          const MaxSnapshotTick& maxSnapshotTick,
                                                          const float deltaServerTicks)
{
    bool reset = false;
    if (!clock.started)
    {
        /* No snapshot yet, so there is nothing to place the clock behind */
        if (maxSnapshotTick.maxServerTick == 0) return {1.0f, false};
        PlaceBehindNewest(clock, maxSnapshotTick.maxServerTick);
    }
    else if (maxSnapshotTick.maxServerTick != clock.lastCheckedServerTick)
    {
        /* A newer snapshot has arrived since the last measurement. At this moment the delay should be exactly the defined delay constant */
        clock.lastCheckedServerTick = maxSnapshotTick.maxServerTick;
        const float interpolationDelay =
            static_cast<float>(static_cast<std::int32_t>(maxSnapshotTick.maxServerTick - clock.interpolatedTick)) -
            clock.fraction;
        const float error = interpolationDelay - static_cast<float>(kInterpolationDelayTicks);
        if (std::abs(error) > kResetTicks)
        {
            PlaceBehindNewest(clock, maxSnapshotTick.maxServerTick);
            reset = true;
        }
        else
        {
            clock.averageError += kErrorWeight * (error - clock.averageError);
        }
    }

    const float rate = std::clamp(1.0f + kRateGain * clock.averageError, kRateMin, kRateMax);
    clock.fraction += deltaServerTicks * rate;
    /* Whole server ticks move out of the fraction, so it stays between 0 and 1 */
    const float whole = std::floor(clock.fraction);
    clock.interpolatedTick += static_cast<std::uint32_t>(whole);
    clock.fraction -= whole;
    return {rate, reset};
}

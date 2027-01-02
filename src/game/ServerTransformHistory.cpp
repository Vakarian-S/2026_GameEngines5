#include "game/ServerTransformHistory.h"

#include "core/TransformBlend.h"

namespace
{
    /**
    * How far a sample sits from the interpolated tick, in server ticks: negative behind it, positive ahead.
    */
    float OffsetOf(const ServerTransformSample& sample, const std::uint32_t interpolatedTick)
    {
        return static_cast<float>(static_cast<std::int32_t>(sample.serverTick - interpolatedTick));
    }
}

ServerTransformSampleResult ServerTransformHistorySample(
    const ServerTransformHistoryComponent& history,
    const std::uint32_t interpolatedTick,
    const float fraction,
    const bool isEntityGone,
    TransformComponent& out
)
{
    /* The time to draw at, as an offset from interpolatedTick */
    const float now = fraction;
    const ServerTransformSample* fromSample = nullptr;
    const ServerTransformSample* toSample = nullptr;
    const ServerTransformSample* latestSample = nullptr;
    const ServerTransformSample* previousSample = nullptr;
    const ServerTransformSample* oldestSample = nullptr;

    for (const ServerTransformSample& sample : history.samples)
    {
        if (sample.serverTick == 0) continue;
        const float sampleOffset = OffsetOf(sample, interpolatedTick);

        /* The closest sample at or behind now, and the closest one ahead of it */
        if (sampleOffset <= now && (!fromSample || sampleOffset > OffsetOf(*fromSample, interpolatedTick))) fromSample =
            &sample;
        if (sampleOffset > now && (!toSample || sampleOffset < OffsetOf(*toSample, interpolatedTick))) toSample = &
            sample;

        /* The newest two samples, for the extrapolation. A new newest pushes the old one down to before */
        if (!latestSample || sampleOffset > OffsetOf(*latestSample, interpolatedTick))
        {
            previousSample = latestSample;
            latestSample = &sample;
        }
        else if (!previousSample || sampleOffset > OffsetOf(*previousSample, interpolatedTick))
        {
            previousSample = &sample;
        }

        if (!oldestSample || sampleOffset < OffsetOf(*oldestSample, interpolatedTick)) oldestSample = &sample;
    }

    /* Every replica is created with one sample, so this only guards against misuse */
    if (!latestSample) return ServerTransformSampleResult::Held;

    /* =============== Normal case: a sample on each side of now =============== */
    if (fromSample && toSample)
    {
        const float fromOffset = OffsetOf(*fromSample, interpolatedTick);
        const float t = (now - fromOffset) / (OffsetOf(*toSample, interpolatedTick) - fromOffset);
        out.position = MATH::Lerp(fromSample->position, toSample->position, t);
        out.orientation = MATH::Slerp(fromSample->orientation, toSample->orientation, t);
        return ServerTransformSampleResult::Interpolated;
    }

    /* =============== Past the newest sample: extrapolate, up to the cap =============== */
    if (!toSample)
    {
        /* A gone replica never extrapolates, and one sample gives no speed to extrapolate from */
        if (isEntityGone || !previousSample)
        {
            out.position = latestSample->position;
            out.orientation = latestSample->orientation;
            return ServerTransformSampleResult::Held;
        }
        const float latestOffset = OffsetOf(*latestSample, interpolatedTick);
        const float previousOffset = OffsetOf(*previousSample, interpolatedTick);
        const float extrapolatedNow = std::min(now, latestOffset + static_cast<float>(kMaxExtrapolationTicks));
        const float t = (extrapolatedNow - previousOffset) / (latestOffset - previousOffset);
        out.position = MATH::Lerp(previousSample->position, latestSample->position, t);
        out.orientation = MATH::Slerp(previousSample->orientation, latestSample->orientation, t);
        /* Past the cap the extrapolation freezes where it got to */
        return extrapolatedNow < now ? ServerTransformSampleResult::Held : ServerTransformSampleResult::Extrapolated;
    }

    /* =============== Before the oldest sample: a new replica, still hidden =============== */
    out.position = oldestSample->position;
    out.orientation = oldestSample->orientation;
    return ServerTransformSampleResult::Held;
}

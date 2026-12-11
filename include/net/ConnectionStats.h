#pragma once
#include <cstdint>

namespace NET
{
    struct ConnectionStats
    {
        /** Current ping in Milliseconds */
        std::int32_t pingMs;
        /** Connection quality measured locally, 0...1.  (Percentage of packets delivered end-to-end in order) */
        float deliveredLocal;
        /** Current data rates for incoming bytes from recent history */
        float inBytesPerSecond;
        /** Current data rates for outgoing bytes from recent history */
        float outBytesPerSecond;
    };
}

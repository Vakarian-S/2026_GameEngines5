#pragma once
#include <cstdint>

namespace NET
{
    /** The interval between ticks where the server sends a snapshot, we send one per tick at the fixed rate of 60 FPS*/
    inline constexpr std::uint32_t kSnapshotIntervalTicks = 1;
    static_assert(kSnapshotIntervalTicks >= 1);
}

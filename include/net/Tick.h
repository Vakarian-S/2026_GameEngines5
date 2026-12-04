#pragma once
#include <cstdint>

namespace NET
{
    /**
     * Whether tick a comes after tick b, also across the wrap from 0xFFFFFFFF back to 0. An equal tick is not newer.
     * Every tick comparison goes through here, because a plain < breaks at the wrap
     * @param a the tick to check
     * @param b the tick to check against
     * @return true when a is newer than b
     */
    inline constexpr bool IsNewerTick(const std::uint32_t a, const std::uint32_t b)
    {
        return static_cast<std::int32_t>(a - b) > 0;
    }

    /**
     * Client only \n The server tick of the last snapshot the client applied, and how many it skipped as old.
     * A reconnect must reset it, because a new server starts again at tick 1
     */
    struct LastSnapshotTick
    {
        /** Server tick of the last applied snapshot. 0 means none yet, since server ticks start at 1 */
        std::uint32_t lastAppliedTick = 0;
        /** Snapshots skipped because their tick was not newer than lastAppliedTick, for E8's stats line */
        std::uint32_t droppedOld = 0;
    };
}
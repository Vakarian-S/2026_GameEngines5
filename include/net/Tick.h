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
     * @par Client Only
     * Tracks the highest server tick the client has received in a snapshot.
     * @warning Reset this max on server change
     * @remarks @c DOCS::Resource
     */
    struct MaxSnapshotTick
    {
        /** Highest server tick received in any snapshot so far. 0 means no snapshot has arrived yet */
        std::uint32_t maxServerTick = 0;
        /** Number of snapshots thrown away for being older than the interpolation delay allows. */
        std::uint32_t droppedOld = 0;
    };
}

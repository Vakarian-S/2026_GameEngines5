#pragma once
#include <cstdint>

#include "core/Components.h"
#include "game/ReplicationComponents.h"
#include "net/SendRates.h"
#include "net/SnapshotInterpolationClock.h"
#include "net/Tick.h"

/**
 * Describes how a server transform sample was obtained from transform history data.
 * @remarks @c DOCS::Netcode
 */
enum class ServerTransformSampleResult : std::uint8_t
{
    Interpolated,
    Extrapolated,
    Held
};

inline constexpr std::uint32_t kMaxExtrapolationTicks = 6;
static_assert(
    kServerTransformHistorySlots * NET::kSnapshotIntervalTicks >= NET::kInterpolationDelayTicks + 2 *
    NET::kSnapshotIntervalTicks);

/**
 * Gets the Transform History Slot number of a given tick
 * @param serverTick tick to find the slot for
 * @return Number of the slot where said tick belongs in
 * @remarks @c DOCS::Netcode
 */
inline std::uint32_t ServerTransformHistorySlot(const std::uint32_t serverTick)
{
    return (serverTick / NET::kSnapshotIntervalTicks) % kServerTransformHistorySlots;
}

/**
 * Writes transform data into a @c ServerTransformHistoryComponent slot for the given tick
 * @param transformHistoryComponent Server Transform History component to write into
 * @param serverTick The number of the server tick to evaluate
 * @param position position at that given tick
 * @param orientation orientation at that given tick
 * @remarks @c DOCS::Netcode
 */
inline void WriteServerTransformHistorySample(ServerTransformHistoryComponent& transformHistoryComponent,
                                              const std::uint32_t serverTick,
                                              const MATH::Vec3 position, const MATH::Quaternion orientation)
{
    if (const std::uint32_t slotTick = transformHistoryComponent.samples[ServerTransformHistorySlot(serverTick)].
            serverTick;
        slotTick == 0 || NET::IsNewerTick(serverTick, slotTick)
    )
    {
        transformHistoryComponent.samples[ServerTransformHistorySlot(serverTick)] = {
            .serverTick = serverTick,
            .position = position,
            .orientation = orientation
        };
    }
}

/**
 * @par Client Only
 * Gets an interpolated sample of the transform of an entity at a given interpolated tick and the server transform history
 * @param history Transform history of the target entity. This will be used to calculate the interpolated transform
 * @param interpolatedTick Integer part of the interpolated tick to use for the transform calculation
 * @param fraction fraction of the interpolated tick
 * @param isEntityGone Whether the entity that owns these transforms is marked as gone.
 * @param out Transform Component that will be updated by this function
 * @return Enum indicating whether the sample was interpolated, extrapolated or held
 * @remarks @c DOCS::Netcode
 */
ServerTransformSampleResult ServerTransformHistorySample(
    const ServerTransformHistoryComponent& history,
    std::uint32_t interpolatedTick,
    float fraction,
    bool isEntityGone,
    TransformComponent& out);

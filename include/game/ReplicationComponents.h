#pragma once
#include <cstdint>

#include "net/ServerEntity.h"
#include "Vector.h"
#include "Quaternion.h"

/** What kind of entity is being replicated, it guides the mesh that its used */
enum class ReplicatedKind : std::uint8_t
{
    Player = 0,
    Boss = 1,
    Projectile = 2,
    Count,
};

/** @par Server Only
 * Indicates that this entity is replicated to clients */
struct ReplicatedComponent
{
    /** The type of entity that is being replicated */
    ReplicatedKind kind;
};

/** @par Client Only
 * Indicates that this entity comes from the server
 * @remarks @c DOCS::Netcode
 */
struct ServerEntityComponent
{
    /** The Server entity data this component copies */
    NET::ServerEntity serverEntity;
    /** The last tick where this entity was updated, to protect against unordered unreliable sends and delete old entities */
    std::uint32_t lastSeenTick = 0;
    /** The first tick where this entity was missing from the snapshot **/
    std::uint32_t goneTick = 0;
};

/** @par Client Only 
 * Indicates that this entity is waiting for the client's interpolation timeline to catch up to spawn
 * @remarks @c DOCS::Netcode @c DOCS::SnapshotInterpolation
 */
struct PendingSpawnComponent
{
    /** The first server tick when the matching entity is supposed to spawn*/
    std::uint32_t firstServerTick;
    /** Kind of entity to be spawned */
    ReplicatedKind kind;
};

/** Number of server ticks stored per replica. 8 covers 133 ms at 60 Hz, which must stay above the render delay plus 2 snapshots */
inline constexpr std::uint32_t kServerTransformHistorySlots = 8;

/**
 * A Sample of the transform of an entity at a given point in time, used for interpolation of replicated entities
 */
struct ServerTransformSample
{
    /** Tick from where this sample was taken, 0 equals free slot */
    std::uint32_t serverTick = 0;
    /** Position of the entity on the server at that tick */
    MATH::Vec3 position;
    /** Orientation of the entity on the server at that tick */
    MATH::Quaternion orientation;
};

/**
 * @par Client Only
 * This component stores the last @c kServerTransformHistorySlots ticks' transforms that came from the
 * server, used for interpolation of replicas. A tick lives in slot (@c tick / @c kSnapshotIntervalTicks) % @c slots
 */
struct ServerTransformHistoryComponent
{
    /** Ring of samples for the transform that came from the server */
    ServerTransformSample samples[kServerTransformHistorySlots];
};
/** Sample size is 4 (tick) + 12 (position) + 16 (orientation), if this changes so does the replica's chunk count */
static_assert(sizeof(ServerTransformSample) == 32);
/** History is 8 samples of 32 bytes, about 49 replicas per 16 KB chunk. Changing the slots or the sample changes that */
static_assert(sizeof(ServerTransformHistoryComponent) == 256);

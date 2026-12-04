#pragma once
#include <cstdint>

#include "net/ServerEntity.h"

/** What kind of entity is being replicated, it guides the mesh that its used */
enum class ReplicatedKind : std::uint8_t
{
    Player = 0,
    Boss = 1,
    Projectile = 2,
    Count,
};

/** Server Only \n Indicates that this entity is replicated to clients */
struct ReplicatedComponent
{
    /** The type of entity that is being replicated */
    ReplicatedKind kind;
};

/** Client Only \n Indicates that this entity comes from the server */
struct ServerEntityComponent
{
    /** The Server entity data this component copies */
    NET::ServerEntity serverEntity;
    /** The last tick where this entity was updated, to protect against unordered unreliable sends and delete old entities */
    std::uint32_t lastSeenTick = 0;
};

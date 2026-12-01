#pragma once
#include <cstdint>

/**
 * World::CreateEntity gives a version of 1 or more. A default Entity{} has version 0, which means no entity
 */
struct Entity
{
    /** Index of the Entity Slot in the world that holds this entity */
    uint32_t index;
    /** Current version of the entity, when the entity gets destroyed its version number its increased */
    uint32_t version;
};


/**
 * Encodes an `Entity` struct into an int64 format, with the upper 32 bits representing the version field, and the 
 * lower 32 bits into the Index. \n\n E.g. {.index = 42, .version = 5} -> 0x000000050000002A
 * @param entity Entity to encode
 * @return Packed int64 of the struct
 */
constexpr std::int64_t ToBits(const Entity entity)
{
    return (static_cast<std::int64_t>(entity.version) << 32) | static_cast<std::int64_t>(entity.index);
}

/**
 * Decodes an int64 into an `Entity` struct, with the upper 32 bits representing the version field, and the 
 * lower 32 bits into the Index. \n\n E.g. 0x000000050000002A -> {.index = 42, .version = 5}
 * @param bits int64 to decode
 * @return Decoded Entity Structure
 */
constexpr Entity FromBits(const std::int64_t bits)
{
    return Entity{
        .index = static_cast<uint32_t>(bits & 0xFFFFFFFF),
        .version = static_cast<uint32_t>((bits >> 32) & 0xFFFFFFFF)
    };
}

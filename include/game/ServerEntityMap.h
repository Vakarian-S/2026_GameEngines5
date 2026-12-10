#pragma once
#include <cstdint>
#include <optional>
#include <vector>

#include "ecs/Entity.h"
#include "net/ServerEntity.h"

class World;

/**
 * @par Client Only
 * A List that contains the mappings between server entity indices and ther related local entities
 * Each index of the array equals a server entity, so that the lookup can go directly to the entry.
 * @remarks @c DOCS::Resource @c DOCS::Netcode
 */
class ServerEntityMap
{
public:
    /**
     * Finds the local Entity equivalent to the given Server Entity data
     * @param world world to search in
     * @param serverEntity Entity data for the entity on the server
     * @return The local entity, or nullOpt if the index, version, or local entity are invalid 
     */
    std::optional<Entity> Find(const World& world, NET::ServerEntity serverEntity) const;


    /**
     * Inserts or updates the mapping from a server entity to a local entity
     * @param serverEntity Server entity identifier whose index and version are stored in the map
     * @param local Local entity associated with the server entity
     */
    void Insert(NET::ServerEntity serverEntity, Entity local);


    /**
     * Removes the mapping for the given server entity if it matches the stored version
     * @param serverEntity Server entity identifier to remove from the map
     */
    void Remove(NET::ServerEntity serverEntity);

private:
    /** A slot on the map, it keeps the local entity and a version that equals the version of the server entity */
    struct Slot
    {
        /** Version only of the server entity, not related to our local entity version */
        std::uint32_t version = 0;
        /** The local entity referenced by the server entity */
        Entity local{};
    };

    /** List of slots of entities replicated from the server, the index of the vector is the index of the server entity */
    std::vector<Slot> slots;
};

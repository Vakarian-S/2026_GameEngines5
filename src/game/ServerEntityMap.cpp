#include "game/ServerEntityMap.h"

#include "ecs/World.h"

std::optional<Entity> ServerEntityMap::Find(const World& world, NET::ServerEntity serverEntity) const
{
    if (serverEntity.index >= slots.size()) return std::nullopt;
    const auto& [version, local] = slots[serverEntity.index];
    if (version != serverEntity.version) return std::nullopt;
    if (!world.DoesEntityExist(local)) return std::nullopt;
    return local;
}

void ServerEntityMap::Insert(const NET::ServerEntity serverEntity, const Entity local)
{
    if (serverEntity.index >= slots.size())
    {
        slots.resize(serverEntity.index + 1);
    }
    slots[serverEntity.index] = {serverEntity.version, local};
}

void ServerEntityMap::Remove(const NET::ServerEntity serverEntity)
{
    if (serverEntity.index >= slots.size()) return;
    if (slots[serverEntity.index].version != serverEntity.version) return;
    slots[serverEntity.index] = {};
}

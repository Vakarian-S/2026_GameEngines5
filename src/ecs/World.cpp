#include "ecs/World.h"

#include <algorithm>
#include <cstring>
#include <new>

namespace
{
    /** Slots and archetype pointers reserved when the world has no arena */
    constexpr uint32_t kHeapReserve = 64;
    /** Archetype pointers reserved when it has one */
    constexpr uint32_t kArchetypeReserve = 64;
}

World::World(const WorldConfig& config)
    : arena(config.arenaBytes),
      memory(arena),
      maxRows(config.arenaBytes > 0 ? config.maxEntities : 0),
      chunkPool(&memory, config.chunkBytes, frameStats),
      entitySlots(&memory),
      archetypes(&memory),
      resources(&memory)
{
    entitySlots.reserve(maxRows > 0 ? maxRows : kHeapReserve);
    if (maxRows > 0) archetypes.reserve(kArchetypeReserve);
}

World::~World()
{
    /* Built with placement new, so each one is destroyed by hand. */
    for (Archetype* archetype : archetypes)
    {
        archetype->~Archetype();
        memory.deallocate(archetype, sizeof(Archetype), alignof(Archetype));
    }
}

uint32_t World::TakeNextEntitySlot()
{
    uint32_t index;
    if (firstFreeEntitySlot != kNoFreeSlot)
    {
        index = firstFreeEntitySlot;
        assert(entitySlots[index].archetype == kFreeSlotArchetype && "the free list points at a live slot");
        assert((entitySlots[index].row == kNoFreeSlot || entitySlots[index].row < entitySlots.size())
            && "the free list links past the slot table");
        /* Recycled slots point to the next recyclable slot */
        firstFreeEntitySlot = entitySlots[index].row;
    }
    else
    {
        /* Grow the table. A new slot starts at version 1, never 0, so a default Entity{} never matches it. */
        index = static_cast<uint32_t>(entitySlots.size());
        assert((maxRows == 0 || index < maxRows) && "the world is full, raise maxEntities");
        entitySlots.push_back({1, kFreeSlotArchetype, 0});
    }
    return index;
}

Entity World::CreateEntityByComponentIds(const std::span<const ComponentValue> componentValues)
{
    const Entity entity = ReserveEntity();
    CreateReserved(entity, componentValues);
    return entity;
}

Entity World::ReserveEntity()
{
    const uint32_t index = TakeNextEntitySlot();
    entitySlots[index].archetype = kReservedArchetype;
    return {index, entitySlots[index].version};
}

void World::CreateReserved(const Entity entity, const std::span<const ComponentValue> componentValues)
{
    assert(
        entity.index < entitySlots.size() &&
        entitySlots[entity.index].archetype == kReservedArchetype && entity.version == entitySlots[entity.index].
        version
        && "the entity is not reserved"
    );
    ComponentMask mask = ComponentMask{0};
    for (const ComponentValue& value : componentValues)
    {
        assert(
            (mask & (ComponentMask{1} << value.id)) == 0 &&
            "CreateReserved got the same component type twice.");
        mask = mask | (ComponentMask{1} << value.id);
    }
    const uint16_t archetypeIndex = ArchetypeIndexFor(mask);
    const uint32_t row = archetypes[archetypeIndex]->AddRow(entity);

    /* Copy the Component Data */
    for (size_t i = 0; i < componentValues.size(); i++)
    {
        std::byte* data = archetypes[archetypeIndex]->ElementAt(componentValues[i].id, row);
        if (data == nullptr) continue;
        std::memcpy(data, componentValues[i].bytes, componentValues[i].size);
    }
    entitySlots[entity.index].archetype = archetypeIndex;
    entitySlots[entity.index].row = row;

    GE5_ECS_COUNT(frameStats, entitiesCreated, 1);
    GE5_ECS_COUNT(frameStats, componentsAdded, componentValues.size());
}

void World::ReleaseReserved(const Entity entity)
{
    if (entity.index >= entitySlots.size() || entitySlots[entity.index].archetype != kReservedArchetype || entitySlots[
        entity.index].version != entity.version)
        return;
    /* The version bump is the invalidation. Every copy of this handle is now stale. */
    entitySlots[entity.index].version++;
    entitySlots[entity.index].archetype = kFreeSlotArchetype;
    /* Store the previous first free slot in this one */
    entitySlots[entity.index].row = firstFreeEntitySlot;
    firstFreeEntitySlot = entity.index;
}

void World::DestroyEntity(const Entity entity)
{
    /* A stale handle is normal, not an error. Something died while someone still held it. */
    if (!DoesEntityExist(entity))
    {
        return;
    }

    /* Read the slot before anything changes it. */
    const uint16_t archetypeIndex = entitySlots[entity.index].archetype;
    const uint32_t row = entitySlots[entity.index].row;

    /* Whoever was in the last row slid into this one and needs their slot corrected. */
    if (const auto [index, version] = archetypes[archetypeIndex]->RemoveRow(row); version != 0)
    {
        entitySlots[index].row = row;
    }

    /* The version bump is the invalidation. Every copy of this handle is now stale. */
    entitySlots[entity.index].version++;
    entitySlots[entity.index].archetype = kFreeSlotArchetype;
    /* Store the previous first free slot in this one */
    entitySlots[entity.index].row = firstFreeEntitySlot;
    firstFreeEntitySlot = entity.index;
    GE5_ECS_COUNT(frameStats, entitiesDestroyed, 1);
}

bool World::DoesEntityExist(const Entity entity) const
{
    /* A default-constructed or garbage handle must answer false, not read past the end. */
    if (entity.index >= entitySlots.size())
    {
        return false;
    }

    return entitySlots[entity.index].version == entity.version &&
        IsEntitySlotAlive(entitySlots[entity.index]);
}

bool World::Locate(const Entity entity, uint16_t& archetype, uint32_t& row) const
{
    if (!DoesEntityExist(entity))
    {
        return false;
    }

    archetype = entitySlots[entity.index].archetype;
    row = entitySlots[entity.index].row;
    return true;
}

void World::CollectMatching(const ComponentMask all, const ComponentMask none, std::vector<Archetype*>& out) const
{
    out.clear();
    for (Archetype* archetype : archetypes)
    {
        const ComponentMask mask = archetype->Mask();
        /*
        * (mask & all) != all    missing a required bit. AND only ever clears bits, so the
        *                        result can equal `all` only if every one of its bits was set.
        * (mask & none) != 0     carries at least one forbidden bit.
        */
        if ((mask & all) != all || (mask & none) != 0)
        {
            continue;
        }
        out.push_back(archetype);
    }
}

void World::ResetFrameStats()
{
    AddStats(runTotals, frameStats);
    frameStats = WorldFrameStats{};
}

WorldStats World::Snapshot() const
{
    WorldStats stats;
    stats.archetypeCount = static_cast<uint32_t>(archetypes.size());
    stats.slotTableSize = static_cast<uint32_t>(entitySlots.size());
    stats.liveEntities = static_cast<uint32_t>(std::ranges::count_if(entitySlots, [](const EntitySlot& item)
    {
        return IsEntitySlotAlive(item);
    }));

    uint32_t totalRows = 0;
    for (const Archetype* archetype : archetypes)
    {
        const uint32_t rows = archetype->Count();
        totalRows += rows;
        if (rows == 0) stats.emptyArchetypes++;
    }
    /* Every live slot owns exactly one row, so the two counts differ only when the slots and archetypes disagree. */
    assert(totalRows == stats.liveEntities && "the live slots and the archetype rows disagree");

    stats.chunksFree = chunkPool.FreeCount();
    return stats;
}

WorldMemoryStats World::MemoryStats() const
{
    return {arena.Stats(), memory.Stats()};
}

void World::AddComponentById(const Entity entity, const ComponentId id, const std::byte* value, const uint32_t size)
{
    assert(id < kMaxComponents);
    if (!DoesEntityExist(entity)) return;
    GE5_ECS_COUNT(frameStats, componentsAdded, 1);

    const ComponentMask currentArchetypeMask = archetypes[entitySlots[entity.index].archetype]->Mask();
    /* Zero bytes are not a valid value for every component, so a component with data must come with its bytes */
    assert((COMPONENTS::InfoOf(id).size == 0 || (value != nullptr && size != 0)) &&
        "a component with data needs a value and a size; only a tag may pass nullptr");
    MoveEntity(entity, currentArchetypeMask | (ComponentMask{1} << id));

    if (value == nullptr || size == 0) return;

    assert(size == COMPONENTS::InfoOf(id).size);

    /* MoveEntity changed the slot, so read it again rather than reusing what was read above. */
    const EntitySlot& slot = entitySlots[entity.index];
    if (std::byte* stored = archetypes[slot.archetype]->ElementAt(id, slot.row))
    {
        std::memcpy(stored, value, size);
    }
}

void World::RemoveComponentById(const Entity entity, const ComponentId id)
{
    assert(id < kMaxComponents);
    if (!DoesEntityExist(entity)) return;
    GE5_ECS_COUNT(frameStats, componentsRemoved, 1);

    const ComponentMask currentArchetypeMask = archetypes[entitySlots[entity.index].archetype]->Mask();
    MoveEntity(entity, currentArchetypeMask & ~(ComponentMask{1} << id));
}

void World::Clear()
{
    for (Archetype* archetype : archetypes)
    {
        archetype->ReleaseChunks();
    }

    uint32_t destroyed = 0;
    for (uint32_t index = 0; index < entitySlots.size(); ++index)
    {
        EntitySlot& slot = entitySlots[index];
        if (slot.archetype == kFreeSlotArchetype) continue;
        const bool wasAlive = IsEntitySlotAlive(slot);
        slot.version++;
        slot.archetype = kFreeSlotArchetype;
        /* Store the previous first free slot in this one */
        slot.row = firstFreeEntitySlot;
        firstFreeEntitySlot = index;
        if (wasAlive) destroyed++;
    }
    GE5_ECS_COUNT(frameStats, entitiesDestroyed, destroyed);
}

bool World::CheckFreeList() const
{
    const auto slotCount = static_cast<uint32_t>(entitySlots.size());
    uint32_t linked = 0;

    for (uint32_t index = firstFreeEntitySlot; index != kNoFreeSlot; index = entitySlots[index].row)
    {
        /* More links than slots means the chain loops back on itself. */
        if (index >= slotCount || linked == slotCount) return false;
        if (entitySlots[index].archetype != kFreeSlotArchetype) return false;
        ++linked;
    }

    const auto freeCount = static_cast<uint32_t>(std::ranges::count_if(entitySlots, [](const EntitySlot& slot)
    {
        return slot.archetype == kFreeSlotArchetype;
    }));
    return linked == freeCount;
}

uint16_t World::ArchetypeIndexFor(const ComponentMask mask)
{
    for (size_t i = 0; i < archetypes.size(); i++)
    {
        if (archetypes[i]->Mask() == mask)
        {
            return static_cast<uint16_t>(i);
        }
    }
    assert(archetypes.size() < kReservedArchetype);
    void* place = memory.allocate(sizeof(Archetype), alignof(Archetype));
    archetypes.push_back(new(place) Archetype(mask, &memory, &chunkPool));
    archetypeGeneration++;
    GE5_ECS_COUNT(frameStats, archetypesCreated, 1);
    return static_cast<uint16_t>(archetypes.size() - 1);
}

void World::MoveEntity(const Entity entity, const ComponentMask newMask)
{
    const EntitySlot slot = entitySlots[entity.index];
    const uint16_t sourceIndex = slot.archetype;
    const uint32_t sourceRow = slot.row;
    const ComponentMask sourceMask = archetypes[sourceIndex]->Mask();

    if (sourceMask == newMask) return;
    GE5_ECS_COUNT(frameStats, migrations, 1);

    const uint16_t destinationIndex = ArchetypeIndexFor(newMask);
    const uint32_t destinationRow = archetypes[destinationIndex]->AddRow(entity);

    /* for each id where both srcMask and newMask have the bit: */
    for (ComponentId id = 0; id < kMaxComponents; id++)
    {
        const std::byte* source = archetypes[sourceIndex]->ElementAt(id, sourceRow);
        std::byte* destination = archetypes[destinationIndex]->ElementAt(id, destinationRow);
        if (source && destination)
        {
            std::memcpy(destination, source, COMPONENTS::InfoOf(id).size);
            GE5_ECS_COUNT(frameStats, bytesCopied, COMPONENTS::InfoOf(id).size);
        }
    }

    auto [movedIndex, movedVersion] = archetypes[sourceIndex]->RemoveRow(sourceRow);
    if (movedVersion != 0) entitySlots[movedIndex].row = sourceRow;
    entitySlots[entity.index].archetype = destinationIndex;
    entitySlots[entity.index].row = destinationRow;
}

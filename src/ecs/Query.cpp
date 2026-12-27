#include "ecs/Query.h"
#include "ecs/World.h"

Query::Query(World& world_, const ComponentMask all_, const ComponentMask none_)
    : world(&world_), all(all_), none(none_), builtAtGeneration(0)
{
}

const std::vector<Archetype*>& Query::Matches()
{
    if (builtAtGeneration != world->ArchetypeGeneration())
    {
        world->CollectMatching(all, none, matches);
        builtAtGeneration = world->ArchetypeGeneration();
    }
    return matches;
}

std::uint32_t Query::Count()
{
    const std::vector<Archetype*>& matchesResult = Matches();
    std::uint32_t totalCount = 0;
    for (const Archetype* archetype : matchesResult)
    {
        totalCount += archetype->Count();
    }
    return totalCount;
}

std::optional<ChunkView> Query::Any()
{
    for (Archetype* archetype : Matches())
    {
        for (Chunk& chunk : archetype->Chunks())
        {
            return ChunkView{archetype, &chunk, all};
        }
    }
    return std::nullopt;
}

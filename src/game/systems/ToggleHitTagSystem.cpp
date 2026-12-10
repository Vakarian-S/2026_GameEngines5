#include "game/systems/ToggleHitTagSystem.h"

#include "ecs/Archetype.h"
#include "ecs/CommandBuffer.h"
#include "ecs/SystemContext.h"
#include "game/Components.h"

ToggleHitTagSystem::ToggleHitTagSystem(World& world, const uint64_t damageEvery_) :
    System("ToggleHitTag", COMPONENTS::MaskOf<DamageableTag>(), COMPONENTS::MaskOf<HitTag>()),
    damageables(world, COMPONENTS::MaskOf<DamageableTag>()),
    damageEvery(damageEvery_)
{
}

void ToggleHitTagSystem::Run(const SystemContext& context)
{
    ++runCount;
    if (runCount % damageEvery != 0) return;

    /* This damage frame does the opposite of the last one */
    hitOn = !hitOn;

    damageables.ForEachChunk([&](const ChunkView chunk)
    {
        const Entity* rows = chunk.Entities();
        for (uint32_t row = 0; row < chunk.Count(); ++row)
        {
            if (hitOn) context.commands.AddComponent<HitTag>(rows[row]);
            else context.commands.RemoveComponent<HitTag>(rows[row]);
        }
    });
}

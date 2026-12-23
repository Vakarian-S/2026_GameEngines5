#include "game/systems/netcode/client/ClientTagLocalPlayerSystem.h"

#include "ecs/CommandBuffer.h"
#include "ecs/SystemContext.h"
#include "game/Components.h"
#include "game/ServerEntityMap.h"
#include "net/LocalPlayerServerEntity.h"

ClientTagLocalPlayerSystem::ClientTagLocalPlayerSystem() :
    System("ClientTagLocalPlayer", 0, 0)
{
}

void ClientTagLocalPlayerSystem::Run(const SystemContext& context)
{
    const auto& [serverEntity] = context.Get<NET::LocalPlayerServerEntity>();
    if (serverEntity.version == 0) return;

    const auto& serverEntityMap = context.Get<ServerEntityMap>();
    const std::optional<Entity> replica = serverEntityMap.Find(context.world, serverEntity);
    if (!replica) return;
    if (context.world.HasComponent<LocalPlayerTag>(*replica)) return;
    context.commands.AddComponent<LocalPlayerTag>(*replica);
}

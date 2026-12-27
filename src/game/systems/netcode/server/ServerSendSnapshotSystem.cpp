#include "game/systems/netcode/server/ServerSendSnapshotSystem.h"

#include <iostream>
#include <vector>

#include "core/Components.h"
#include "core/time/FixedStep.h"
#include "ecs/SystemContext.h"
#include "game/Components.h"
#include "game/ReplicationComponents.h"
#include "net/SendRates.h"
#include "net/ServerSocket.h"

ServerSendSnapshotSystem::ServerSendSnapshotSystem(World& world) :
    System("ServerSendSnapshot",
           COMPONENTS::MaskOf<TransformComponent, ReplicatedComponent, ConnectionComponent, AuthorizedConnectionTag>(),
           COMPONENTS::MaskOf<>()),
    replicated(world, COMPONENTS::MaskOf<TransformComponent, ReplicatedComponent>()),
    recipients(world, COMPONENTS::MaskOf<ConnectionComponent, AuthorizedConnectionTag>())
{
}

void ServerSendSnapshotSystem::Run(const SystemContext& context)
{
    const std::uint64_t ticks = context.Get<FixedTickCount>().ticks;
    if (ticks % NET::kSnapshotIntervalTicks != 0) return;
    if (recipients.Count() == 0) return;

    /* =============== Build =============== */
    snapshot.tick = static_cast<std::uint32_t>(ticks);
    snapshot.entries.clear();
    replicated.ForEachChunk([this](ChunkView chunk)
    {
        const Entity* entities = chunk.Entities();
        const ReplicatedComponent* kinds = chunk.Column<ReplicatedComponent>();
        const TransformComponent* transforms = chunk.Column<TransformComponent>();
        const std::uint32_t rows = chunk.Count();
        for (std::uint32_t row = 0; row < rows; ++row)
        {
            const MATH::Vec3& position = transforms[row].position;
            const MATH::Quaternion& orientation = transforms[row].orientation;
            snapshot.entries.push_back({
                .serverEntity = {.index = entities[row].index, .version = entities[row].version},
                .kind = static_cast<std::uint8_t>(kinds[row].kind),
                .position = {position.x, position.y, position.z},
                .orientation = {orientation.i, orientation.j, orientation.k, orientation.w}
            });
        }
    });
    const std::vector<std::byte> bytes = NET::WriteNetMessage(snapshot);

    /* =============== Send =============== */
    auto& server = context.Get<NET::ServerSocket>();
    recipients.ForEachChunk([this, &server, &bytes](ChunkView chunk)
    {
        const ConnectionComponent* connections = chunk.Column<ConnectionComponent>();
        const std::uint32_t rows = chunk.Count();
        for (std::uint32_t row = 0; row < rows; ++row)
        {
            const std::uint32_t handle = connections[row].gnsConnectionHandle;
            if (maxUnfragmentedBytes == 0) maxUnfragmentedBytes = server.GetMaxUnfragmentedBytes(handle);
            server.Send(handle, bytes, NET::NetSendMode::Unreliable);
        }
    });

    if (!warnedSpansPackets && maxUnfragmentedBytes > 0 && bytes.size() > static_cast<std::size_t>(maxUnfragmentedBytes))
    {
        std::cout << "[Server] snapshot of " << bytes.size() << " bytes spans several packets\n";
        warnedSpansPackets = true;
    }
}

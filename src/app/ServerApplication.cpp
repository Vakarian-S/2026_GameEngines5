#include "app/ServerApplication.h"

#include <iostream>

#include "app/SceneIndex.h"
#include "core/time/FixedStep.h"
#include "ecs/Phase.h"
#include "ecs/SystemRegistry.h"
#include "utils/Profiler.h"
#include "core/Components.h"
#include "ecs/Query.h"
#include "app/NetworkArguments.h"
#include "ecs/World.h"
#include "game/Components.h"
#include "net/ServerSocket.h"


#include <optional>
#include <span>
#include <charconv>
#include <stdexcept>
#include <string>
#include <string_view>
#include <chrono>
#include <thread>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>


namespace
{
    /** Ticks the server runs each second. One tick is one fixed step */
    constexpr double kTicksPerSecond = 60.0;
    /** How long the server polls GNS after closing its clients. */
    constexpr std::chrono::milliseconds kCloseWait{200};

    /** True when Ctrl+Q is waiting in the console's input. Reads and drops every other record */
    bool IsCloseCommandTriggered()
    {
        const HANDLE handle = GetStdHandle(STD_INPUT_HANDLE);
        DWORD count = 0;
        /* Fails when stdin is not a console, such as a pipe from a script, and then returns false */
        while (GetNumberOfConsoleInputEvents(handle, &count) && count > 0)
        {
            INPUT_RECORD record{};
            DWORD read = 0;
            if (!ReadConsoleInput(handle, &record, 1, &read) || read == 0) return false;

            if (record.EventType != KEY_EVENT) continue;
            const KEY_EVENT_RECORD& key = record.Event.KeyEvent;
            const bool ctrlHeld = (key.dwControlKeyState & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) != 0;
            if (key.bKeyDown && key.wVirtualKeyCode == 'Q' && ctrlHeld) return true;
        }
        return false;
    }

    /**
     * Reads --ticks N from the command line.
     *  @return N, or no value when the flag is missing. Throws when N is missing, not a number, or 0
     */
    std::optional<std::uint64_t> GetTickLifespan(const int argc, char* argv[])
    {
        /* Wrap argv in a span and skip argv[0] */
        const auto args = std::span(argv, argc).subspan(1);
        const auto flag = std::ranges::find(args, std::string_view("--ticks"));
        if (flag == args.end()) return std::nullopt;

        const auto value = std::next(flag);
        if (value == args.end()) throw std::invalid_argument("--ticks needs a number, such as --ticks 600");

        const std::string_view text = *value;
        std::uint64_t ticks = 0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), ticks);
        /* Bad when it is not a number, has extra characters after the number, or is 0 */
        if (error != std::errc() || end != text.data() + text.size() || ticks == 0)
            throw std::invalid_argument("--ticks needs a number above 0, not \"" + std::string(text) + "\"");
        return ticks;
    }
}

ServerApplication::ServerApplication(int argc, char* argv[]) :
    networkSettings(ReadNetworkSettings(argc, argv)),
    sceneManager(Scenes(), assetLoader, networkSettings)
{
    PrintNetworkSettings(networkSettings);
    if (const auto& fake = networkSettings.fakeNetwork)
        networkLibrary.SetFakeNetwork(fake->lagMs, fake->jitterAverageMs, fake->jitterMaxMs, fake->lossPercent);
    tickLifespan = GetTickLifespan(argc, argv);
    frameCap.SetFramesPerSecond(kTicksPerSecond);
    const std::size_t sceneIndex = PickScene(argc, argv);
    sceneManager.Start(sceneIndex);
}

void ServerApplication::Run()
{
    auto query = Query(sceneManager.GetCurrentScene().GetWorld(),
                       COMPONENTS::MaskOf<TransformComponent, FixedStepRowTag>());

    while (
        (!tickLifespan || tickCount < *tickLifespan) &&
        !IsCloseCommandTriggered()
    )
    {
        Profiler::BeginFrame();
        SystemRegistry& systems = sceneManager.GetCurrentScene().GetSystems();
        {
            PROFILE_SCOPE("[Server]: Network");
            /* GNS's connection changes go to the World only when its scene asked for them with a queue */
            const std::span<const NET::ConnectionEvent> connectionEvents = networkLibrary.PollConnectionEvents();
            if (auto* queue = sceneManager.GetCurrentScene().GetWorld().GetResources().TryGet<
                NET::ConnectionEventQueue>())
            {
                queue->events.insert(queue->events.end(), connectionEvents.begin(), connectionEvents.end());
            }
        }
        {
            PROFILE_SCOPE("[Server]: Fixed Update");
            tickCount++;
            sceneManager.GetCurrentScene().GetWorld().GetResources().Set<FixedTickCount>({.ticks = tickCount});
            systems.RunPhase(Phase::Fixed, FixedStep::kFixedTimeStep);

            if (tickCount % static_cast<int>(kTicksPerSecond) == 0)
            {
                /* The query matches only the bottom row, so one Mario from the first chunk is enough */
                bool printed = false;
                query.ForEachChunk([this, &printed](ChunkView chunk)
                {
                    if (printed || chunk.Count() == 0) return;
                    printed = true;
                    std::cout << "tick " << tickCount << ", mario x " <<
                        chunk.Column<TransformComponent>()[0].position.x << "\n";
                });
            }
        }
        {
            PROFILE_SCOPE("[Server]: Wait");
            frameCap.Wait();
        }
        Profiler::EndFrame();
    }
    CloseClients();
    std::cout << "Ran for " << tickCount << " ticks" << std::endl;
}

void ServerApplication::CloseClients()
{
    Resources& resources = sceneManager.GetCurrentScene().GetWorld().GetResources();
    auto* server = resources.TryGet<NET::ServerSocket>();
    if (!server) return;

    auto connections = Query(sceneManager.GetCurrentScene().GetWorld(), COMPONENTS::MaskOf<ConnectionComponent>());
    connections.ForEachChunk([server](ChunkView chunk)
    {
        const ConnectionComponent* connectionsComponents = chunk.Column<ConnectionComponent>();
        const uint32_t rows = chunk.Count();
        for (uint32_t i = 0; i < rows; ++i)
        {
            server->Close(connectionsComponents[i].gnsConnectionHandle, "Server shutting down");
        }
    });

    /* GNS sends on its own thread, so give it time before GNS stops */
    const auto end = std::chrono::steady_clock::now() + kCloseWait;
    while (std::chrono::steady_clock::now() < end)
    {
        networkLibrary.PollConnectionEvents();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

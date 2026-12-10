#include "game/systems/SimulateLoadSystem.h"

#include <SDL3/SDL_atomic.h>
#include <SDL3/SDL_timer.h>

SimulateLoadSystem::SimulateLoadSystem() : System("SimulateLoad", 0, 0)
{
}

void SimulateLoadSystem::SetLoad(const double milliseconds_, const uint32_t spikeEvery_)
{
    milliseconds = milliseconds_;
    spikeEvery = spikeEvery_;
    frameCount = 0;
}

void SimulateLoadSystem::Run(const SystemContext&)
{
    ++frameCount;
    if (milliseconds <= 0.0) return;
    if (spikeEvery != 0 && frameCount % spikeEvery != 0) return;

    const uint64_t end = SDL_GetTicksNS() + static_cast<uint64_t>(milliseconds * 1e6);
    /* Spins rather than sleeps, so the CPU works the way real game code would */
    while (SDL_GetTicksNS() < end)
    {
        SDL_CPUPauseInstruction();
    }
}
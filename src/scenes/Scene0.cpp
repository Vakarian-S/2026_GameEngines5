#include "scenes/Scene0.h"

#include <iostream>
#include <SDL3/SDL.h>

#include "MMath.h"
#include "core/Components.h"
#include "core/FlyCameraController.h"
#include "core/AssetLoader.h"
#include "core/systems/DrawRenderablesSystem.h"
#include "game/Components.h"
#include "game/systems/ToggleHitTagSystem.h"
#include "game/systems/WrapIntoBoxSystem.h"
#include "physics/Components.h"
#include "physics/systems/UpdatePositionSystem.h"
#include "utils/Profiler.h"

Scene0::Scene0() :
    world(WorldConfig{kEntityCount, kWorldArenaBytes}),
    systems(world),
    flyCameraController(MATH::Vec3(0.0f, 0.0f, 40.0f), MATH::Vec3(0.0f, 0.0f, 0.0f))
{
}


void Scene0::HandleEvents(const SDL_Event& sdlEvent)
{
    flyCameraController.HandleEvent(sdlEvent);
}

bool Scene0::OnCreate(AssetLoader& assetLoader)
{
    {
        PROFILE_SCOPE_ECS(world, "OnCreate");
        cubeMesh = assetLoader.CreateCube();
        const TextureHandle mario = assetLoader.CreateTexture("assets/textures/mario_main.png");
        const TextureHandle skull = assetLoader.
            CreateTexture("assets/textures/skull_texture.jpg");
        const auto shinyMario = assetLoader.CreateMaterial({
            .albedo = mario, .shininess = 32.0f, .specularStrength = 0.5f
        });
        const auto matteSkull = assetLoader.CreateMaterial({
            .albedo = skull, .shininess = 4.0f, .specularStrength = 0.1f
        });
        materials = {matteSkull, shinyMario};
        for (uint32_t i = 0; i < kEntityCount; ++i)
        {
            /* The cell this entity sits in, counted from one corner of the grid */
            const uint32_t column = i % kGridSide;
            const uint32_t row = (i / kGridSide) % kGridSide;
            const uint32_t layer = i / (kGridSide * kGridSide);
            /* Moves the grid's centre onto the origin */
            constexpr float centre = 0.5f * static_cast<float>(kGridSide - 1);

            const TransformComponent transform{
                .position = MATH::Vec3(
                    (static_cast<float>(column) - centre) * kGridSpacing,
                    (static_cast<float>(row) - centre) * kGridSpacing,
                    (static_cast<float>(layer) - centre) * kGridSpacing)
            };
            /* Each entity gets a different speed between -1.5 and 1.5 m/s on each axis, so the grid breaks up as it moves */
            const PHYSICS::VelocityComponent velocity{
                MATH::Vec3(0.5f * static_cast<float>(static_cast<int>(i % 7) - 3),
                           0.5f * static_cast<float>(static_cast<int>(i % 5) - 2),
                           0.5f * static_cast<float>(static_cast<int>(i % 3) - 1))
            };
            const RenderableComponent renderable{cubeMesh, materials[i % 2]};

            /* The tag picks the archetype, so the two kinds of cube are two calls. */
            if (i < kDamageCount)
            {
                world.CreateEntity(transform, velocity, renderable, DamageableTag{});
            }
            else
            {
                world.CreateEntity(transform, velocity, renderable);
            }
        }

        /* =============== Camera =============== */
        world.GetResources().Insert<Camera>();
        
        systems.Add(Phase::Fixed, std::make_unique<UpdatePositionSystem>(world));
        systems.Add(Phase::Fixed, std::make_unique<WrapIntoBoxSystem>(world, kBoxHalfWidth));
        systems.Add(Phase::Update, std::make_unique<ToggleHitTagSystem>(world, kDamageEvery));
        systems.Add(Phase::Extract, std::make_unique<DrawRenderablesSystem>(world));
    }
    return true;
}

void Scene0::OnDestroy()
{
    /* Folds the final frame into the run totals, which Main prints. */
    world.ResetFrameStats();
}

void Scene0::Update(const float deltaTime, const InputState& input)
{
    world.ResetFrameStats();
    flyCameraController.Update(deltaTime);
    world.GetResources().Get<Camera>().view = flyCameraController.View();
}

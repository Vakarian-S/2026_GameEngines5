#pragma once

#include "TutorialIslandLayout.h"
#include "core/Camera.h"
#include "core/Components.h"
#include "core/Scene.h"
#include "ecs/SystemRegistry.h"
#include "ecs/World.h"
#include "core/Light.h"

/**
 * Small Tutorial Island to learn to play the game. With only AI Opponents
 */
class TutorialIslandScene : public Scene
{
public:
    TutorialIslandScene();
    ~TutorialIslandScene() override;

    bool OnCreate(AssetLoader& assetLoader) override;
    void Update(float deltaTime, const InputState& input) override;
    void OnDestroy() override;
    void HandleEvents(const SDL_Event& sdlEvent) override;

    /** @return This scene's lighting */
    SceneLighting GetLighting() const override
    {
        return {.ambient = kAmbient, .lights = std::span<const Light>(kLights.data(), kLights.size())};
    }

    /** @return This scene's skybox */
    CubeMapHandle GetSky() const override { return sky; }
    /** @return This scene's world */
    World& GetWorld() override { return world; }
    /** @return This scene's Systems */
    SystemRegistry& GetSystems() override { return systems; }

private:
    /* =============== Private Functions =============== */
    /** Loads all the renderables to be used */
    void LoadAssets(AssetLoader& assetLoader);
    /** Sets up all these world resources */
    void SetupResources(AssetLoader& assetLoader);
    /** Adds all the system to use in this scene */
    void SetupSystems();
    /** Creates all the starting entities */
    void SpawnStartingEntities();

    /** Generates all map/terrain assets on the scene */
    void GenerateMap();
    /** Generates the floor assets and puts them on the scene */
    void SpawnFloor();
    /** Generates environment props and puts them on the scene */
    void SpawnProps();
    /** Puts an invisible wall around each group of props that blocks creatures */
    void SpawnWalls();

private:
    /* =============== Private Renderables =============== */
    ModelHandle wolfLizardModel{};
    std::uint32_t wolfLizardIdleClip{};
    RenderableComponent floorRenderable;
    RenderableComponent lagoonRenderable;
    std::array<RenderableComponent, static_cast<size_t>(PropKind::Count)> propRenderables;

    /* =============== Private Lights =============== */
    static constexpr MATH::Vec3 kAmbient = MATH::Vec3(0.26f, 0.29f, 0.32f);
    /** Day lights: a warm white sun and a faint blue fill light from the other side */
    static constexpr std::array<Light, 2> kLights{
        {
            /* Sun */
            {
                .position = MATH::Vec3(-135.0f, 240.0f, 105.0f), .color = MATH::Vec3(1.0f, 0.95f, 0.82f),
                .range = 1000.0f,
                .intensity = 117249.0f
            },
            /* Fill */
            {
                .position = MATH::Vec3(70.0f, 60.0f, -60.0f), .color = MATH::Vec3(0.70f, 0.85f, 1.0f),
                .range = 1000.0f,
                .intensity = 2178.0f
            },
        }
    };

private:
    World world;
    /** Every system this scene runs */
    SystemRegistry systems;
    /** The boss fight scene's night skybox */
    CubeMapHandle sky;
    /** The boss fight scene's collider wires. Off at the start; C turns them on and off */
    System* drawColliders = nullptr;
};

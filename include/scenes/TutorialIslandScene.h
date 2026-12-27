#pragma once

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

    /** @return the boss fight scene's blue-purple ambient, the sky light and the two torches */
    SceneLighting GetLighting() const override
    {
        return {.ambient = kAmbient, .lights = std::span<const Light>(kLights.data(), kLights.size())};
    }

    /** @return the boss fight scene's night skybox */
    CubeMapHandle GetSky() const override { return sky; }
    /** @return the boss fight scene's world, so Main can read its counters */
    World& GetWorld() override { return world; }
    /** @return the boss fight scene's systems, so the frame loop can run their phases */
    SystemRegistry& GetSystems() override { return systems; }

private:
    /* =============== Private Functions =============== */
    /** Loads all the renderables to be used */
    void LoadAssets(AssetLoader& assetLoader);
    /** Sets up all these world resources */
    void SetupResources();
    /** Adds all the system to use in this scene */
    void SetupSystems();
    /** Creates all the starting entities */
    void SpawnStartingEntities();

    /** Generates all map/terrain assets on the scene */
    void GenerateMap();
    /** Generates the floor assets and puts them on the scene */
    void GenerateFloor();
    /** Generates the tree assets and puts them on the scene */
    void GenerateTrees();
    /** Generates environment doodads and puts them on the scene */
    void GenerateDoodads();

private:
    /* =============== Private Renderables =============== */
    RenderableComponent floorRenderable;
    RenderableComponent lagoonRenderable;

    /* =============== Private Lights =============== */
    static constexpr MATH::Vec3 kAmbient = MATH::Vec3(0.105f, 0.140f, 0.065f);
    /** Day lights: a yellow-green sun and a faint green fill light from the other side */
    static constexpr std::array<Light, 2> kLights{
        {
            /* Sun */
            {
                .position = MATH::Vec3(-55.0f, 75.0f, 30.0f), .color = MATH::Vec3(0.95f, 1.0f, 0.60f),
                .range = 1000.0f,
                .intensity = 7641.0f
            },
            /* Fill */
            {
                .position = MATH::Vec3(70.0f, 60.0f, -60.0f), .color = MATH::Vec3(0.45f, 0.75f, 0.40f),
                .range = 1000.0f,
                .intensity = 1936.0f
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

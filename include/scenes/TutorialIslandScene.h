#pragma once

#include "core/Camera.h"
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
        return {};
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
    /* =============== Private Members =============== */
    /** Light that reaches every surface in the boss fight scene. A blue-purple close to the sky's flat upper colour (0.15, 0.16, 0.25 linear) */
    static constexpr MATH::Vec3 kAmbient = MATH::Vec3(0.12f, 0.12f, 0.2f);
    /** The boss fight scene's lights: a lavender sky light far off to the right, and a warm light just in front of each torch on the back wall */
    static constexpr std::array<Light, 3> kLights{
        {
            {
                .position = MATH::Vec3(22.0f, 8.0f, -8.0f), .color = MATH::Vec3(0.6f, 0.55f, 1.0f), .range = 60.0f,
                .intensity = 650.0f
            },
            {
                .position = MATH::Vec3(-6.0f, 0.6f, -9.6f), .color = MATH::Vec3(0.6f, 0.3f, 0.08f), .range = 8.0f,
                .intensity = 15.0f
            },
            {
                .position = MATH::Vec3(6.0f, 0.6f, -9.6f), .color = MATH::Vec3(0.6f, 0.3f, 0.08f), .range = 8.0f,
                .intensity = 15.0f
            },
        }
    };
    World world;
    /** Every system this scene runs */
    SystemRegistry systems;
    /** The boss fight scene's night skybox */
    CubeMapHandle sky;
    /** The boss fight scene's collider wires. Off at the start; C turns them on and off */
    System* drawColliders = nullptr;
};

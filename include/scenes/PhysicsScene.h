#pragma once
#include <array>

#include "core/Camera.h"
#include "core/FlyCameraController.h"
#include "core/Handles.h"
#include "core/Scene.h"
#include "ecs/SystemRegistry.h"
#include "ecs/World.h"

class PhysicsScene : public Scene
{
public:
    PhysicsScene();
    ~PhysicsScene() override = default;

    bool OnCreate(AssetLoader& assetLoader) override;
    void OnDestroy() override;
    void Update(float deltaTime, const InputState& input) override;
    void HandleEvents(const SDL_Event& sdlEvent) override;

    /** @return the camera this scene is seen through */
    const Camera& GetCamera() const override { return camera; }

    /** @return the ambient light and the lights of the current scene */
    SceneLighting GetLighting() const override
    {
        return {
            .ambient = MATH::Vec3(0.05f, 0.05f, 0.06f),
            .lights = kLights
        };
    }

    /** @return this scene's world, so Main can read its counters */
    World& GetWorld() override { return world; }

    /** @return this scene's systems, so the frame loop can run their phases */
    SystemRegistry& GetSystems() override { return systems; }

private:
    /** The three lights of this scene: a warm key light, a cool fill, and a rim light behind */
    static constexpr std::array<Light, 3> kLights{
        {
            {.position = MATH::Vec3(3.0f, 4.0f, 5.0f), .color = MATH::Vec3(0.9f, 0.85f, 0.75f), .range = 25.0f, .intensity = 52.0f},
            {.position = MATH::Vec3(-4.0f, 1.0f, 3.0f), .color = MATH::Vec3(0.15f, 0.18f, 0.25f), .range = 20.0f, .intensity = 27.0f},
            {.position = MATH::Vec3(0.0f, 3.0f, -5.0f), .color = MATH::Vec3(0.6f, 0.6f, 0.7f), .range = 20.0f, .intensity = 35.0f},
        }
    };

    /** Most entities alive at once */
    static constexpr uint32_t kMaxEntities = 16;
    /** Bytes in the world's slab. Each archetype reserves kMaxEntities rows*/
    static constexpr std::size_t kWorldArenaBytes = 256 * 1024;

    World world;
    /** Every system this scene runs */
    SystemRegistry systems;
    /** Camera for the scene */
    Camera camera;

    /** Controller to move the camera with user input */
    FlyCameraController flyCameraController;

    /** Pointer to the drawCollider System, used to turn it on and off, */
    System* drawColliders = nullptr;
    /** Pointer to the drawPickRay System, turned on and off together with drawColliders */
    System* drawPickRay = nullptr;
    /** Pointer to the Draw Grab Line System, turned on and off together with drawColliders */
    System* drawGrabLines = nullptr;
    /** Pointer to the drawRenderables System, used to turn it on and off, */
    System* drawRenderables = nullptr;
    
    MeshHandle marioMesh;
    MaterialHandle marioMaterial;
    MeshHandle cubeMesh;
    MaterialHandle cubeMaterial;
    
    /** Spawns all the entities on the scene */
    void SpawnShapes();
};

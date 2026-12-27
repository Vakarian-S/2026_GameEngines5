#include "scenes/TutorialIsland/TutorialIslandScene.h"

#include "MMath.h"
#include "core/AssetLoader.h"
#include "core/systems/DrawRenderablesSystem.h"
#include "scenes/TutorialIsland/TutorialIslandLayout.h"

namespace
{
    /* =============== Constants =============== */
    /** Most entities, living or reserved that the scene can have */
    constexpr uint32_t kMaxEntities = 256;
    /** Bytes in the world's slab. Each archetype takes at least one 16 KB chunk.*/
    constexpr std::size_t kWorldArenaBytes = 256 * 1024;
}

TutorialIslandScene::TutorialIslandScene() :
    world(WorldConfig{kMaxEntities, kWorldArenaBytes}),
    systems(world)
{
}

TutorialIslandScene::~TutorialIslandScene()
{
}

void TutorialIslandScene::LoadAssets(AssetLoader& assetLoader)
{
    /* =============== Sky =============== */
    sky = assetLoader.CreateCubemap("assets/skyboxes/sunken_ruins/");
    /* =============== Terrain =============== */
    const TextureHandle floorTexture = assetLoader.CreateTexture("assets/textures/sunken_ruins/ground.png");
    const MeshHandle floorMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/ground.obj");
    const MaterialHandle floorMaterial = assetLoader.CreateMaterial({
        .albedo = floorTexture, .shininess = 8.0f, .specularStrength = 0.03f
    });
    floorRenderable = {floorMesh, floorMaterial};
    /* =============== Lagoon =============== */
    const TextureHandle lagoonTexture = assetLoader.CreateTexture("assets/textures/sunken_ruins/water.png");
    const MeshHandle lagoonMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/water.obj");
    const MaterialHandle lagoonMaterial = assetLoader.CreateMaterial({
        .albedo = lagoonTexture, .shininess = 90.0f, .specularStrength = 0.8f
    });
    lagoonRenderable = {lagoonMesh, lagoonMaterial};
    /* =============== Trees =============== */
    const TextureHandle foliageTexture = assetLoader.CreateTexture("assets/textures/sunken_ruins/foliage.png");
    const MaterialHandle foliageMaterial = assetLoader.CreateMaterial({
        .albedo = foliageTexture, .shininess = 8.0f, .specularStrength = 0.02f
    });
    const MeshHandle palmAMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/palm_a.obj");
    const MeshHandle palmBMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/palm_b.obj");
    const MeshHandle palmCMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/palm_c.obj");
    const MeshHandle palmGiantMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/palm_giant.obj");
    propRenderables = {
        RenderableComponent{palmAMesh, foliageMaterial},
        RenderableComponent{palmBMesh, foliageMaterial},
        RenderableComponent{palmCMesh, foliageMaterial},
        RenderableComponent{palmGiantMesh, foliageMaterial},
    };
}

void TutorialIslandScene::SetupResources()
{
    /* =============== Camera =============== */
    /* Camera for initial render */
    world.GetResources().Insert<Camera>(Camera{
        .view = MATH::MMath::lookAt(MATH::Vec3(0.f, 24.f, 17.f), MATH::Vec3(0.f, 0.f, 0.f),
                                    MATH::Vec3(0.f, 1.f, 0.f))
    });
}

void TutorialIslandScene::SetupSystems()
{
    systems.Add(Phase::Extract, std::make_unique<DrawRenderablesSystem>(world));
}

void TutorialIslandScene::SpawnStartingEntities()
{
}

void TutorialIslandScene::GenerateFloor()
{
    world.CreateEntity(
        TransformComponent{
            .position = MATH::Vec3(0.f, 0.f, 0.f),
            .scale = MATH::Vec3(1.0f, 1.0f, 1.0f)
        },
        floorRenderable
    );
    world.CreateEntity(
        TransformComponent{
            .position = MATH::Vec3(0.f, 0.f, 0.f),
            .scale = MATH::Vec3(1.0f, 1.0f, 1.0f)
        },
        lagoonRenderable
    );
}

void TutorialIslandScene::GenerateProps()
{
    /* =============== Trees =============== */
    for (const auto& treeProp : kTreeProps)
    {
        world.CreateEntity(
            TransformComponent{
                .position = treeProp.position,
                .scale = treeProp.scale,
                .orientation = treeProp.orientation
            },
            propRenderables[static_cast<size_t>(treeProp.kind)]
        );
    }
}

bool TutorialIslandScene::OnCreate(AssetLoader& assetLoader)
{
    LoadAssets(assetLoader);
    SetupResources();
    SetupSystems();
    GenerateFloor();
    GenerateProps();
    return true;
}

void TutorialIslandScene::Update(float deltaTime, const InputState& input)
{
    world.ResetFrameStats();
}

void TutorialIslandScene::OnDestroy()
{
    world.ResetFrameStats();
}

void TutorialIslandScene::HandleEvents(const SDL_Event& sdlEvent)
{
}

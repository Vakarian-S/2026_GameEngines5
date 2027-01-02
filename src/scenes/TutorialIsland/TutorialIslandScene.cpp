#include "scenes/TutorialIsland/TutorialIslandScene.h"

#include <SDL3/SDL_scancode.h>

#include "MMath.h"
#include "core/AssetLoader.h"
#include "core/InputState.h"
#include "core/ModelLibrary.h"
#include "core/TeamColours.h"
#include "core/systems/AdvanceAnimatorsSystem.h"
#include "core/systems/DrawModelsSystem.h"
#include "core/systems/DrawRenderablesSystem.h"
#include "core/systems/StorePreviousStepTransformSystem.h"
#include "game/Components.h"
#include "game/systems/ApplyLocalInputSystem.h"
#include "game/systems/ChooseFacingSystem.h"
#include "game/systems/FollowCameraSystem.h"
#include "game/systems/MovePlayersSystem.h"
#include "game/systems/RotateCharactersSystem.h"
#include "physics/Components.h"
#include "physics/systems/ResolveCollisions2DSystem.h"
#include "physics/systems/DrawCollidersSystem.h"
#include "physics/systems/UpdatePositionSystem.h"
#include "scenes/TutorialIsland/TutorialIslandLayout.h"

namespace
{
    /* =============== Constants =============== */
    /** Most entities, living or reserved that the scene can have */
    constexpr uint32_t kMaxEntities = 512;
    /** Bytes in the world's slab. Each archetype takes at least one 16 KB chunk.*/
    constexpr std::size_t kWorldArenaBytes = 512 * 1024;
    /** Position where the players spawn on the arena */
    constexpr MATH::Vec3 kPlayerSpawn = MATH::Vec3(5.f, 0.0f, 0.f);
    /** Speed of the player character */
    constexpr float kPlayerSpeed = 6.0f;
    /** The team colours of the two lizards, as places in TeamColours*/
    constexpr std::uint8_t kPlayerColour = 1;
    constexpr std::uint8_t kDummyColour = 8;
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
    /* =============== Player =============== */
    wolfLizardModel = assetLoader.CreateModel("assets/models/wolf_lizard_06_brute.vknmodel");
    wolfLizardIdleClip = assetLoader.GetAnimationClip(wolfLizardModel, "idle");
    /* =============== Trees =============== */
    const TextureHandle foliageTexture = assetLoader.CreateTexture("assets/textures/sunken_ruins/foliage.png");
    const MaterialHandle foliageMaterial = assetLoader.CreateMaterial({
        .albedo = foliageTexture, .shininess = 8.0f, .specularStrength = 0.02f
    });
    const MeshHandle palmAMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/palm_a.obj");
    const MeshHandle palmBMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/palm_b.obj");
    const MeshHandle palmCMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/palm_c.obj");
    const MeshHandle palmGiantMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/palm_giant.obj");
    /* =============== Stone =============== */
    const TextureHandle stoneTexture = assetLoader.CreateTexture("assets/textures/sunken_ruins/stone.png");
    const MaterialHandle stoneMaterial = assetLoader.CreateMaterial({
        .albedo = stoneTexture, .shininess = 12.f, .specularStrength = 0.08f
    });
    /* =============== Stone Prop Meshes =============== */
    const MeshHandle fernMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/fern.obj");
    const MeshHandle rockMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/rock.obj");
    const MeshHandle columnMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/column.obj");
    const MeshHandle columnStumpMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/column_stump.obj");
    const MeshHandle brazierMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/brazier.obj");
    const MeshHandle columnDrumMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/column_drum.obj");
    const MeshHandle obeliskMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/obelisk.obj");
    const MeshHandle gateMesh = assetLoader.CreateMesh("assets/meshes/sunken_ruins/gate.obj");

    propRenderables = {
        RenderableComponent{palmAMesh, foliageMaterial},
        RenderableComponent{palmBMesh, foliageMaterial},
        RenderableComponent{palmCMesh, foliageMaterial},
        RenderableComponent{palmGiantMesh, foliageMaterial},
        RenderableComponent{fernMesh, foliageMaterial},
        RenderableComponent{rockMesh, stoneMaterial},
        RenderableComponent{columnMesh, stoneMaterial},
        RenderableComponent{columnStumpMesh, stoneMaterial},
        RenderableComponent{brazierMesh, stoneMaterial},
        RenderableComponent{columnDrumMesh, stoneMaterial},
        RenderableComponent{obeliskMesh, stoneMaterial},
        RenderableComponent{gateMesh, stoneMaterial},
    };
}

void TutorialIslandScene::SetupResources(AssetLoader& assetLoader)
{
    /* =============== Team Colours =============== */
    world.GetResources().Insert<TeamColours>();
    /* =============== Camera =============== */
    /* Camera for initial render */
    world.GetResources().Insert<Camera>(Camera{
        .view = MATH::MMath::lookAt(MATH::Vec3(0.f, 24.f, 17.f), MATH::Vec3(0.f, 0.f, 0.f),
                                    MATH::Vec3(0.f, 1.f, 0.f))
    });
    /* =============== Models =============== */
    world.GetResources().Insert<ModelLibrarySource>(ModelLibrarySource{&assetLoader.GetModelLibrary()});
}

void TutorialIslandScene::SetupSystems()
{
    /* =============== Fixed =============== */
    systems.Add(Phase::Fixed, std::make_unique<StorePreviousStepTransformSystem>(world));
    systems.Add(Phase::Fixed, std::make_unique<ChooseFacingSystem>(world));
    systems.Add(Phase::Fixed, std::make_unique<RotateCharactersSystem>(world));
    systems.Add(Phase::Fixed, std::make_unique<MovePlayersSystem>(world, kPlayerSpeed));
    systems.Add(Phase::Fixed, std::make_unique<UpdatePositionSystem>(world));
    systems.Add(Phase::Fixed, std::make_unique<ResolveCollisions2DSystem>(world));
    /* =============== Update =============== */
    systems.Add(Phase::Update, std::make_unique<ApplyLocalInputSystem>(world));
    systems.Add(Phase::Update, std::make_unique<FollowCameraSystem>(world));
    systems.Add(Phase::Update, std::make_unique<AdvanceAnimatorsSystem>(world));
    /* =============== Extract =============== */
    systems.Add(Phase::Extract, std::make_unique<DrawModelsSystem>(world));
    systems.Add(Phase::Extract, std::make_unique<DrawRenderablesSystem>(world));
    drawColliders = systems.Add(Phase::Extract, std::make_unique<DrawCollidersSystem>(world));
}

void TutorialIslandScene::SpawnStartingEntities()
{
    /* =============== Main Player =============== */
    const TransformComponent transform{.position = kPlayerSpawn};
    world.CreateEntity(
        transform,
        PreviousStepTransformComponent{.transform = transform},
        PHYSICS::CircleColliderComponent{
            .radius = 1.0f,
        },
        PHYSICS::VelocityComponent{},
        FacingComponent{},
        ModelRenderableComponent{.modelHandle = wolfLizardModel, .teamColour = kPlayerColour},
        AnimatorComponent{.clip = wolfLizardIdleClip, .progress = 0.0f, .loops = true},
        PlayerCommandComponent{},
        LocalPlayerTag{}
    );
    /* =============== Enemy Dummy =============== */
    const TransformComponent dummyTransform{.position = MATH::Vec3(10.f, 0.0f, 5.f)};
    world.CreateEntity(
        dummyTransform,
        PreviousStepTransformComponent{.transform = dummyTransform},
        PHYSICS::VelocityComponent{},
        PHYSICS::CircleColliderComponent{
            .radius = 1.0f,
        },
        ModelRenderableComponent{.modelHandle = wolfLizardModel, .teamColour = kDummyColour},
        AnimatorComponent{.clip = wolfLizardIdleClip, .progress = 0.45f, .loops = true}
    );
}

void TutorialIslandScene::SpawnFloor()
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

void TutorialIslandScene::SpawnProps()
{
    /* =============== Props =============== */
    for (const auto& prop : kSceneProps)
    {
        world.CreateEntity(
            TransformComponent{
                .position = prop.position,
                .scale = prop.scale,
                .orientation = prop.orientation
            },
            propRenderables[static_cast<size_t>(prop.kind)]
        );
    }
}

void TutorialIslandScene::SpawnWalls()
{
    /* =============== Invisible Walls =============== */
    for (const WallPlacement& wall : kSceneWalls)
    {
        world.CreateEntity(
            TransformComponent{.position = wall.position, .orientation = wall.orientation},
            PHYSICS::RectangleColliderComponent{.halfExtents = wall.halfExtents}
        );
    }
}

bool TutorialIslandScene::OnCreate(AssetLoader& assetLoader)
{
    LoadAssets(assetLoader);
    SetupResources(assetLoader);
    SetupSystems();
    SpawnFloor();
    SpawnProps();
    SpawnWalls();
    SpawnStartingEntities();
    return true;
}

void TutorialIslandScene::Update(float deltaTime, const InputState& input)
{
    world.ResetFrameStats();
    if (input.Pressed(SDL_SCANCODE_C))
    {
        systems.SetEnabled(drawColliders, !systems.IsEnabled(drawColliders));
    }
}

void TutorialIslandScene::OnDestroy()
{
    world.ResetFrameStats();
}

void TutorialIslandScene::HandleEvents(const SDL_Event& sdlEvent)
{
}

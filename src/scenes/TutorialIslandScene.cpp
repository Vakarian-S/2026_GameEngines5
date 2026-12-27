#include "scenes/TutorialIslandScene.h"

#include "MMath.h"
#include "core/AssetLoader.h"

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
}

void TutorialIslandScene::SpawnStartingEntities()
{
}

bool TutorialIslandScene::OnCreate(AssetLoader& assetLoader)
{
    LoadAssets(assetLoader);
    SetupResources();
    return true;
}

void TutorialIslandScene::Update(float deltaTime, const InputState& input)
{
}

void TutorialIslandScene::OnDestroy()
{
}

void TutorialIslandScene::HandleEvents(const SDL_Event& sdlEvent)
{
}



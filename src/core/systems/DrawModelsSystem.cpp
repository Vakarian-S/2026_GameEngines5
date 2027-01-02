#include "core/systems/DrawModelsSystem.h"

#include <cassert>
#include <span>

#include "core/Components.h"
#include "core/DrawList.h"
#include "core/ModelLibrary.h"
#include "core/SkinningList.h"
#include "core/TeamColours.h"
#include "core/TransformBlend.h"
#include "core/animation/Pose.h"
#include "core/time/FixedStep.h"
#include "ecs/Archetype.h"
#include "ecs/SystemContext.h"

namespace
{
    /**
     * Adds one draw item per submesh.
     * @param drawList the list to add to
     * @param library where the model's mesh and submeshes are
     * @param renderable the entity's model, and how this entity draws it
     * @param modelMatrix where the entity sits in the world
     * @param skinItem index to the skin item in skinning item list this collection of submeshes will use for animating
     */
    void AddSubmeshes(DrawList& drawList, const ModelLibrary& library, const ModelRenderableComponent& renderable,
                      const MATH::Matrix4& modelMatrix, const std::uint32_t skinItem)
    {
        assert(renderable.teamColour < kMaxTeamColours && "The team colour table has no such entry");
        const ModelAsset& model = library.Get(renderable.modelHandle);
        assert(model.submeshCount <= kMaxSubmeshes);
        for (std::uint32_t i = 0; i < model.submeshCount; ++i)
        {
            const Submesh& submesh = model.submeshes[i];
            drawList.push_back({
                .mesh = model.meshHandle,
                .material = submesh.material,
                .transform = modelMatrix,
                /* The BLAS holds the whole mesh, so one submesh casts for all of them */
                .castsShadow = renderable.castsShadow && i == 0,
                .teamColour = submesh.usesTeamColour ? renderable.teamColour : std::uint8_t{0},
                .firstIndex = submesh.firstIndex,
                .indexCount = submesh.indexCount,
                .skinItem = skinItem
            });
        }
    }

    /**
     * Poses one character and adds its skin matrices to the list.
     * @param skinningList the list to add to
     * @param modelLibrary where the model's skeleton and clips are
     * @param modelRenderableComponent which model the character has
     * @param animatorComponent which clip it plays, and how far along it is
     * @param jointPoses scratch vector to store the joint poses
     * @param jointToModel scratch vector to store the joint transformation matrices
     * @return the place of the new item in the list, for DrawItem::skinItem
     */
    std::uint32_t AddSkin(SkinningList& skinningList, const ModelLibrary& modelLibrary,
                          const ModelRenderableComponent& modelRenderableComponent, const AnimatorComponent& animatorComponent,
                          std::vector<VKNModelJointPose>& jointPoses, std::vector<MATH::Matrix4>& jointToModel)
    {
        const ModelAsset& model = modelLibrary.Get(modelRenderableComponent.modelHandle);
        assert(model.animation != nullptr && "An entity has an AnimatorComponent, but its model has no animation");
        const VKNAnimation& animation = *model.animation;
        assert(animatorComponent.clip < animation.clips.size() && "This model has no such clip");

        const std::size_t jointCount = animation.joints.size();
        jointPoses.resize(jointCount);
        jointToModel.resize(jointCount);

        const std::size_t firstJointIndex = skinningList.skinMatrices.size();
        skinningList.skinMatrices.resize(firstJointIndex + jointCount);

        const std::span<MATH::Matrix4> skinMatrices = std::span(skinningList.skinMatrices).subspan(firstJointIndex);
        SamplePose(animation.clips[animatorComponent.clip], animatorComponent.progress, jointPoses);
        BuildJointMatrices(animation.joints, jointPoses, jointToModel, skinMatrices);

        skinningList.items.push_back({
            .mesh = model.meshHandle, .firstJoint = static_cast<std::uint32_t>(firstJointIndex)
        });
        return static_cast<std::uint32_t>(skinningList.items.size() - 1);
    }
}

DrawModelsSystem::DrawModelsSystem(World& world) :
    System("DrawModels",
           COMPONENTS::MaskOf<
               TransformComponent,
               ModelRenderableComponent,
               PreviousStepTransformComponent,
               AnimatorComponent
           >(), 0),
    raw(world, COMPONENTS::MaskOf<TransformComponent, ModelRenderableComponent>(),
        COMPONENTS::MaskOf<PreviousStepTransformComponent>()),
    renderInterpolated(world,
                       COMPONENTS::MaskOf<TransformComponent, ModelRenderableComponent,
                                          PreviousStepTransformComponent>())
{
}

void DrawModelsSystem::Run(const SystemContext& context)
{
    assert(context.Get<DrawListTarget>().list != nullptr && "DrawModels runs in Extract, which hands it a draw list");
    DrawList& drawList = *context.Get<DrawListTarget>().list;
    assert(
        context.Get<ModelLibrarySource>().library != nullptr &&
        "No ModelLibrarySource resource found, make sure the scene its inserting the resource on creation");
    const ModelLibrary& library = *context.Get<ModelLibrarySource>().library;
    assert(
        context.Get<SkinningListTarget>().list != nullptr &&
        "DrawModels runs in Extract, which hands it a skinning list");
    SkinningList& skinningList = *context.Get<SkinningListTarget>().list;
    const float fixedStepAlpha = context.Get<FixedStepAlpha>().alpha;

    uint32_t total = 0;
    for (const Archetype* archetype : raw.Matches()) total += archetype->Count();
    for (const Archetype* archetype : renderInterpolated.Matches()) total += archetype->Count();
    /* Room for every submesh a model can have, so the list takes one block from the frame arena */
    drawList.reserve(drawList.size() + total * kMaxSubmeshes);

    raw.ForEachChunk([&](const ChunkView chunk)
    {
        const TransformComponent* transforms = chunk.Column<TransformComponent>();
        const ModelRenderableComponent* models = chunk.Column<ModelRenderableComponent>();
        const AnimatorComponent* animators = chunk.TryColumn<AnimatorComponent>();
        const uint32_t rows = chunk.Count();
        for (uint32_t row = 0; row < rows; ++row)
        {
            const std::uint32_t skinItem = animators != nullptr
                                               ? AddSkin(skinningList, library, models[row], animators[row], poses,
                                                         jointToModel)
                                               : kNoSkinItem;
            AddSubmeshes(drawList, library, models[row], ModelMatrix(transforms[row]), skinItem);
        }
    });
    renderInterpolated.ForEachChunk([&](const ChunkView chunk)
    {
        const TransformComponent* transforms = chunk.Column<TransformComponent>();
        const ModelRenderableComponent* models = chunk.Column<ModelRenderableComponent>();
        const PreviousStepTransformComponent* previous = chunk.Column<PreviousStepTransformComponent>();
        const AnimatorComponent* animators = chunk.TryColumn<AnimatorComponent>();
        const uint32_t rows = chunk.Count();
        for (uint32_t row = 0; row < rows; ++row)
        {
            const std::uint32_t skinItem = animators != nullptr
                                               ? AddSkin(skinningList, library, models[row], animators[row], poses,
                                                         jointToModel)
                                               : kNoSkinItem;
            AddSubmeshes(drawList, library, models[row],
                         ModelMatrix(BlendTransforms(previous[row].transform, transforms[row], fixedStepAlpha)), skinItem);
        }
    });
}

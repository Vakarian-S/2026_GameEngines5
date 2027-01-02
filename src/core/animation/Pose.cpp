#include "core/animation/Pose.h"

#include <algorithm>
#include <cassert>

#include "MMath.h"
#include "math/Interpolation.h"

void SamplePose(const VKNModelClip& clip, const float progress, const std::span<VKNModelJointPose> posesToFill)
{
    assert(progress >= 0.0f && progress <= 1.0f);
    const std::size_t jointCount = posesToFill.size();
    assert(clip.poses.size() == clip.keyCount * jointCount && "The span needs one pose per joint");
    /* 80 keys have 79 gaps between them. The whole part of place is the key before this moment */
    const float place = progress * static_cast<float>(clip.keyCount - 1);
    /* At progress 1 the key before would be the last key, and no key comes after it */
    const std::uint32_t before = std::min(static_cast<std::uint32_t>(place), clip.keyCount - 2);
    const float mix = place - static_cast<float>(before);

    for (std::size_t joint = 0; joint < jointCount; joint++)
    {
        const VKNModelJointPose& from = clip.poses[before * jointCount + joint];
        const VKNModelJointPose& to = clip.poses[(before + 1) * jointCount + joint];
        posesToFill[joint].rotation = MATH::Slerp(from.rotation, to.rotation, mix);
        posesToFill[joint].translation = MATH::Lerp(from.translation, to.translation, mix);
    }
}

void BuildJointMatrices(const std::vector<VKNModelJoint>& joints, const std::span<const VKNModelJointPose> poses,
                        const std::span<MATH::Matrix4> jointToModelMatrices, const std::span<MATH::Matrix4> skinMatrices)
{
    assert(poses.size() == joints.size());
    assert(jointToModelMatrices.size() == joints.size());
    assert(skinMatrices.size() == joints.size());

    for (std::size_t i = 0; i < joints.size(); i++)
    {
        const VKNModelJoint& joint = joints[i];
        const MATH::Matrix4 localTransform = MATH::MMath::translate(poses[i].translation) * MATH::MMath::toMatrix4(
            poses[i].rotation);
        jointToModelMatrices[i] = joint.parent < 0 ? localTransform : jointToModelMatrices[joint.parent] * localTransform;
        skinMatrices[i] = jointToModelMatrices[i] * joint.inverseBind;
    }
}

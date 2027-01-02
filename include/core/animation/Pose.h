#pragma once
#include <span>
#include <vector>

#include "core/LoadVKNModel.h"

/**
 * Takes a sample of a given pose at a given time based on the animation clip provided. Stores the sampled pose joints
 * in the given span of poses.
 * @param clip the clip to read
 * @param progress how far along the clip is, from 0 to 1
 * @param posesToFill collection of empty poses for every joint that this function will fill.
 */
void SamplePose(const VKNModelClip& clip, float progress, std::span<VKNModelJointPose> posesToFill);

/**
 * Creates the Matrices that are used to move and rotate the joints to fit the specified pose
 * @param joints The joints to move with the matrices
 * @param poses The desired poses for all the joints we want to move
 * @param jointToModelMatrices Matrices that move a joint from its local space to model space
 * @param skinMatrices Matrices that move a vertex from it's rest position to its posed position
 */
void BuildJointMatrices(const std::vector<VKNModelJoint>& joints, std::span<const VKNModelJointPose> poses,
                        std::span<MATH::Matrix4> jointToModelMatrices, std::span<MATH::Matrix4> skinMatrices);
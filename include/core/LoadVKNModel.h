#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "Matrix.h"
#include "Quaternion.h"
#include "Vector.h"


/**
 * One vertex of the mesh: Positions, normals, Uvs.
 */
struct VKNModelVertex
{
    /** Where the vertex is, as x, y and z. The shader reads it at location 0. */
    MATH::Vec3 position;
    /** The vertex's normal as a Vec3, The shader reads it at location 1. */
    MATH::Vec3 normal;
    /** Where the vertex sits on the texture, from 0 to 1. The shader reads it at location 2 */
    MATH::Vec2 uv;
};
static_assert(sizeof(VKNModelVertex) == 32);

/**
 * Which joints influence one vertex, and how much.
 */
struct VKNModelVertexWeights
{
    /** Up to 4 joints that influence the vertex, as places in VKNAnimation::joints. An unused slot is 0 */
    std::uint8_t joints[4];
    /** How much the joint in the same slot influences the vertex. The four add up to 255. An unused slot is 0 */
    std::uint8_t weights[4];
};
static_assert(sizeof(VKNModelVertexWeights) == 8);

/**
 * A specific pose for a joint at a given time, indicating how the joint sits on its parent
 */
struct VKNModelJointPose
{
    /** How the joint is turned, in its parent's space */
    MATH::Quaternion rotation;
    /** The way from the parent to the joint in metres, in the parent's space */
    MATH::Vec3 translation;
};
static_assert(sizeof(VKNModelJointPose) == 28);


/**
 * A piece of the mesh with its own material
 */
struct VKNSubmesh
{
    /** The material's name from Blender, such as "painted" or "team" */
    std::string name;
    /** The material's colour as linear RGB, from 0 to 1 */
    MATH::Vec3 colour;
    /** True when the submesh uses the model's texture. False means it only has its colour */
    bool hasTexture;
    /** True when the submesh shows the team colour. The engine then ignores colour above */
    bool usesTeamColour;
    /** Roughness of the material for this submesh */
    float roughness;
    /** Metallic value of the material for this submesh */
    float metallic;
    /** Emissive colour of this material */
    MATH::Vec3 emissive;
    /** Where the submesh starts in VKNModel::indices */
    std::uint32_t firstIndex;
    /** How many indices the submesh has. Three make one triangle */
    std::uint32_t indexCount;
};

/**
 * A single joint or "bone" of our model
 */
struct VKNModelJoint
{
    /** The joint's name from Blender, such as "foreL" */
    std::string name;
    /** The parent's place in VKNAnimation::joints, or -1 for the root. A parent always comes before its children */
    std::int32_t parent;
    /** How the joint sits on its parent when no clip plays */
    VKNModelJointPose restPose;
    /** Takes a vertex from the model's space to the joint's space in the rest pose. The joint can then carry it */
    MATH::Matrix4 inverseBind;
};

/**
 * A single animation clip from the model. Contains all the info needed to play
 */
struct VKNModelClip
{
    /** The clip's name from Blender, such as "idle" */
    std::string name;
    /** How long the clip takes. The last key sits at this time */
    float seconds;
    /** How many moments the clip stores. The first is at 0, and the time between two keys is always the same */
    std::uint32_t keyCount;
    /** One pose per joint for each key. The pose of a joint at a key is poses[key * joints.size() + joint] */
    std::vector<VKNModelJointPose> poses;
};

/** 
 * A Model's animation, with all the joints involved and the model clips
 */
struct VKNAnimation
{
    /** The skeleton. Weights, parents and poses all name a joint by its place in this list */
    std::vector<VKNModelJoint> joints;
    /** Every movement in the file, in file order */
    std::vector<VKNModelClip> clips;
};

/**
 * The Engines model format, it contains the info for vertices, the weights, the indices, the submeshes, the
 * texture name, the skeleton and the clips.
 * @warning The animation gets moved after creation, so its empty
 */
struct VKNModel
{
    /** Every distinct vertex. Vertices that share a position, a normal and a UV are stored once. */
    std::vector<VKNModelVertex> vertices;
    /** Joints of the skeleton and their weights for each vertex */
    std::vector<VKNModelVertexWeights> weights;
    /** Indices for the model */
    std::vector<std::uint32_t> indices;
    /** name, colour, first index, count */
    std::vector<VKNSubmesh> submeshes;
    /** Corresponding texture filename */
    std::string texture;
    /** The skeleton and clips for the animations */
    VKNAnimation animation;
};

/**
 * Reads a .vknmodel. Throws std::runtime_error when the file is broken.
 * @param bytes the whole file
 * @param name the file's name, for the error messages
 * @return everything in the file
 */
VKNModel LoadModelFile(const std::vector<char>& bytes, const std::string& name);

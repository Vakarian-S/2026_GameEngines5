/*
 * Tests for LoadModelFile, on the brute's real .vknmodel. Some checks break a copy of its bytes in memory first.
 * Also for SamplePose and BuildJointMatrices, on the brute's clips and on a small arm with round numbers.
 * Built as their own program.
 *
 * They use the loader, the pose math and the math library but no SDL.
 *
 * One program, one test: it counts its own checks and returns non zero if any of them fail.
 */

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include "MMath.h"
#include "Matrix.h"
#include "core/LoadVKNModel.h"
#include "core/animation/Pose.h"

namespace
{
    int checks = 0;
    int failures = 0;

    constexpr const char* Pass = "\x1b[1;32m";
    constexpr const char* Fail = "\x1b[1;91m";
    constexpr const char* Reset = "\x1b[0m";

    /* =============== What the brute holds =============== */
    constexpr std::size_t kSubmeshes = 2;
    constexpr std::size_t kJoints = 37;
    constexpr std::size_t kVertices = 3472;
    constexpr std::size_t kIndices = 8646;
    constexpr std::size_t kClips = 14;

    /* =============== Where its bytes are =============== */
    constexpr std::size_t kVersionAt = 4;
    constexpr std::size_t kSubmeshCountAt = 8;
    constexpr std::size_t kJointCountAt = 12;
    constexpr std::size_t kVertexCountAt = 16;
    constexpr std::size_t kIndexCountAt = 20;
    constexpr std::size_t kClipCountAt = 24;
    constexpr std::size_t kSubmeshesAt = 92;
    constexpr std::size_t kSubmeshBytes = 80;
    constexpr std::size_t kJointsAt = kSubmeshesAt + kSubmeshes * kSubmeshBytes;
    constexpr std::size_t kJointBytes = 128;
    constexpr std::size_t kWeightsAt = kJointsAt + kJoints * kJointBytes + kVertices * sizeof(VKNModelVertex);
    constexpr std::size_t kIndicesAt = kWeightsAt + kVertices * sizeof(VKNModelVertexWeights);
    constexpr std::size_t kClipsAt = kIndicesAt + kIndices * sizeof(std::uint32_t);
    /* These count from the start of one submesh, joint or clip */
    constexpr std::size_t kSubmeshFirstIndex = 72;
    constexpr std::size_t kSubmeshIndexCount = 76;
    constexpr std::size_t kJointParent = 32;
    constexpr std::size_t kClipSeconds = 32;
    constexpr std::size_t kClipKeyCount = 36;

    constexpr std::uint32_t kBiggest = std::numeric_limits<std::uint32_t>::max();

    /** Prints one named expectation, and remembers whether it held. */
    void Check(const std::string& what, const bool held)
    {
        ++checks;
        if (!held) ++failures;
        std::cout << (held ? "  pass  " : "  FAIL  ") << what << "\n";
    }

    /** @return true if both numbers are the same, except for float rounding */
    bool Near(const float a, const float b)
    {
        return std::abs(a - b) < 0.0001f;
    }

    std::vector<char> ReadBrute()
    {
        std::ifstream file(VKN_TEST_MODEL, std::ios::binary);
        return std::vector<char>(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }

    /** @return a copy of the bytes with one 4 byte value replaced */
    template <typename T>
    std::vector<char> With(std::vector<char> bytes, const std::size_t offset, const T value)
    {
        static_assert(sizeof(T) == 4);
        std::memcpy(bytes.data() + offset, &value, sizeof(T));
        return bytes;
    }

    /** Checks that the load throws, and that the message names the file and gives the right reason */
    void CheckThrows(const std::string& what, const std::vector<char>& bytes, const std::string& reason)
    {
        std::string message = "it loaded";
        bool held = false;
        try
        {
            (void)LoadModelFile(bytes, "broken.vknmodel");
        }
        catch (const std::runtime_error& error)
        {
            message = error.what();
            held = message.starts_with("broken.vknmodel: ") && message.find(reason) != std::string::npos;
        }
        catch (const std::exception& error)
        {
            message = std::string("the wrong exception, ") + error.what();
        }
        Check(what, held);
        if (!held) std::cout << "        expected '" << reason << "', got: " << message << "\n";
    }

    /** @return the biggest distance between a number in the matrix and the same one in the identity */
    float DistanceFromIdentity(const MATH::Matrix4& matrix)
    {
        float biggest = 0.0f;
        for (int i = 0; i < 16; ++i)
        {
            const float expected = i % 5 == 0 ? 1.0f : 0.0f;
            biggest = std::fmax(biggest, std::abs(matrix[i] - expected));
        }
        return biggest;
    }

    void CheckContents(const VKNModel& brute)
    {
        std::cout << "\n===== What the brute holds =====\n";
        const std::vector<VKNModelJoint>& joints = brute.animation.joints;
        const std::vector<VKNModelClip>& clips = brute.animation.clips;
        Check("3472 vertices", brute.vertices.size() == kVertices);
        Check("one set of weights per vertex", brute.weights.size() == kVertices);
        Check("8646 indices", brute.indices.size() == kIndices);
        Check("37 joints", joints.size() == kJoints);
        Check("14 clips", clips.size() == kClips);
        Check("the texture's name", brute.texture == "wolf_lizard_06_brute.jpg");

        Check("2 submeshes", brute.submeshes.size() == kSubmeshes);
        if (brute.submeshes.size() == kSubmeshes)
        {
            const VKNSubmesh& painted = brute.submeshes[0];
            const VKNSubmesh& team = brute.submeshes[1];
            Check("the submeshes are 'painted' and 'team'", painted.name == "painted" && team.name == "team");
            Check("both submeshes have the texture", painted.hasTexture && team.hasTexture);
            Check("the team submesh is red", team.colour.x > 0.9f && team.colour.y < 0.1f && team.colour.z < 0.1f);
            Check("painted has roughness 0.82 and no metal", Near(painted.roughness, 0.82f) && Near(painted.metallic, 0.0f));
            Check("team has roughness 0.62 and a little metal", Near(team.roughness, 0.62f) && Near(team.metallic, 0.05f));
            Check("only the team submesh takes the team colour", !painted.usesTeamColour && team.usesTeamColour);
            Check("painted does not glow", Near(painted.emissive.x, 0.0f) && Near(painted.emissive.y, 0.0f) &&
                  Near(painted.emissive.z, 0.0f));
            Check("team glows with 20% of its colour", Near(team.emissive.x, 0.2f * team.colour.x) &&
                  Near(team.emissive.y, 0.2f * team.colour.y) && Near(team.emissive.z, 0.2f * team.colour.z));
            Check("the submeshes cover every index once", painted.firstIndex == 0 && team.firstIndex == painted.indexCount &&
                  team.firstIndex + team.indexCount == kIndices);
        }

        bool unitNormals = true;
        for (const VKNModelVertex& vertex : brute.vertices)
        {
            const MATH::Vec3& n = vertex.normal;
            unitNormals = unitNormals && std::abs(std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z) - 1.0f) < 0.01f;
        }
        Check("every normal has length 1", unitNormals);

        bool fullWeights = true;
        for (const VKNModelVertexWeights& vertex : brute.weights)
        {
            const int sum = vertex.weights[0] + vertex.weights[1] + vertex.weights[2] + vertex.weights[3];
            fullWeights = fullWeights && sum == 255;
        }
        Check("the four weights of every vertex add up to 255", fullWeights);

        bool posesFit = !clips.empty();
        bool unitRotations = !clips.empty();
        for (const VKNModelClip& clip : clips)
        {
            posesFit = posesFit && clip.poses.size() == clip.keyCount * kJoints;
            for (const VKNModelJointPose& pose : clip.poses)
            {
                const MATH::Quaternion& q = pose.rotation;
                const float length = std::sqrt(q.i * q.i + q.j * q.j + q.k * q.k + q.w * q.w);
                unitRotations = unitRotations && std::abs(length - 1.0f) < 0.01f;
            }
        }
        Check("every clip has one pose per joint and key", posesFit);
        Check("every rotation in the clips has length 1", unitRotations);
        Check("the first clip is 'idle'", !clips.empty() && clips[0].name == "idle");
    }

    /** @return true if both points are the same, except for float rounding */
    bool Near(const MATH::Vec3& a, const MATH::Vec3& b)
    {
        return Near(a.x, b.x) && Near(a.y, b.y) && Near(a.z, b.z);
    }

    /** @return true if both are the same rotation. q and -q turn a joint the same way, so both count */
    bool SameRotation(const MATH::Quaternion& a, const MATH::Quaternion& b)
    {
        return Near(std::abs(a.i * b.i + a.j * b.j + a.k * b.k + a.w * b.w), 1.0f);
    }

    bool SamePose(const VKNModelJointPose& a, const VKNModelJointPose& b)
    {
        return SameRotation(a.rotation, b.rotation) && Near(a.translation, b.translation);
    }

    /** @return a turn around Z, so it stays in the XY plane */
    MATH::Quaternion TurnZ(const float degrees)
    {
        const float half = degrees * 0.5f * 3.14159265f / 180.0f;
        return MATH::Quaternion(std::cos(half), MATH::Vec3(0.0f, 0.0f, std::sin(half)));
    }

    /* The brute must look exactly like its mesh in the rest pose. A parent read wrong, or a matrix with rows and
     * columns swapped, breaks it */
    void CheckRestPose(const VKNModel& brute)
    {
        std::cout << "\n===== The rest pose moves no vertex =====\n";
        const std::vector<VKNModelJoint>& joints = brute.animation.joints;
        std::vector<VKNModelJointPose> poses;
        int roots = 0;
        for (const VKNModelJoint& joint : joints)
        {
            if (joint.parent < 0) ++roots;
            poses.push_back(joint.restPose);
        }
        Check("one joint has no parent", roots == 1);

        std::vector<MATH::Matrix4> jointToModel(joints.size());
        std::vector<MATH::Matrix4> skinMatrices(joints.size());
        BuildJointMatrices(joints, poses, jointToModel, skinMatrices);
        float worst = 0.0f;
        for (const MATH::Matrix4& skin : skinMatrices) worst = std::fmax(worst, DistanceFromIdentity(skin));
        Check("every skin matrix is the identity", !joints.empty() && worst < 0.001f);
    }

    /** Every key of every clip must come back as the file stores it */
    void CheckSampleOnKeys(const VKNModel& brute)
    {
        std::cout << "\n===== SamplePose on a key =====\n";
        bool keysMatch = !brute.animation.clips.empty();
        bool lastKeysMatch = !brute.animation.clips.empty();
        std::vector<VKNModelJointPose> poses(brute.animation.joints.size());
        for (const VKNModelClip& clip : brute.animation.clips)
        {
            for (std::uint32_t key = 0; key < clip.keyCount; ++key)
            {
                SamplePose(clip, static_cast<float>(key) / static_cast<float>(clip.keyCount - 1), poses);
                for (std::size_t joint = 0; joint < poses.size(); ++joint)
                {
                    const bool same = SamePose(poses[joint], clip.poses[key * poses.size() + joint]);
                    keysMatch = keysMatch && same;
                    if (key == clip.keyCount - 1) lastKeysMatch = lastKeysMatch && same;
                }
            }
        }
        Check("every key of every clip", keysMatch);
        Check("progress 1 gives the last key", lastKeysMatch);
    }

    /** A clip with round numbers: 3 keys and 2 joints. So 0.25 is halfway in the first gap, and 0.75 in the second */
    void CheckSampleBetweenKeys()
    {
        std::cout << "\n===== SamplePose between two keys =====\n";
        VKNModelClip clip{
            .name = "made up",
            .seconds = 1.0f,
            .keyCount = 3,
            .poses = {
                {TurnZ(0.0f), MATH::Vec3(0.0f, 0.0f, 0.0f)}, {TurnZ(0.0f), MATH::Vec3(0.0f, 2.0f, 0.0f)},
                {TurnZ(0.0f), MATH::Vec3(10.0f, 0.0f, 0.0f)}, {TurnZ(90.0f), MATH::Vec3(0.0f, 4.0f, 0.0f)},
                {TurnZ(0.0f), MATH::Vec3(30.0f, 0.0f, 0.0f)}, {TurnZ(170.0f), MATH::Vec3(0.0f, 4.0f, 0.0f)},
            }
        };
        std::vector<VKNModelJointPose> poses(2);

        SamplePose(clip, 0.25f, poses);
        Check("the first joint is halfway in the first gap",
              SamePose(poses[0], {TurnZ(0.0f), MATH::Vec3(5.0f, 0.0f, 0.0f)}));
        Check("the second joint turns 45 of its 90 degrees",
              SamePose(poses[1], {TurnZ(45.0f), MATH::Vec3(0.0f, 3.0f, 0.0f)}));

        SamplePose(clip, 0.75f, poses);
        Check("the first joint is halfway in the second gap",
              SamePose(poses[0], {TurnZ(0.0f), MATH::Vec3(20.0f, 0.0f, 0.0f)}));
        Check("the second joint is between 90 and 170 degrees", SameRotation(poses[1].rotation, TurnZ(130.0f)));

        /* Blender can write a key as -q. It is the same rotation, so the joint must not turn the long way around */
        clip.poses[3].rotation = -clip.poses[3].rotation;
        SamplePose(clip, 0.25f, poses);
        Check("a key with the opposite sign still turns the short way", SameRotation(poses[1].rotation, TurnZ(45.0f)));
    }

    /** An arm along X: the shoulder at 0, the elbow at 5 and the hand at 9. The wrist vertex sits at 7 */
    void CheckPosedArm()
    {
        std::cout << "\n===== BuildJointMatrices poses an arm =====\n";
        const auto makeJoint = [](const char* name, const std::int32_t parent, const float onParent, const float inModel)
        {
            return VKNModelJoint{
                .name = name,
                .parent = parent,
                .restPose = {MATH::Quaternion(), MATH::Vec3(onParent, 0.0f, 0.0f)},
                .inverseBind = MATH::MMath::translate(-inModel, 0.0f, 0.0f)
            };
        };
        const std::vector<VKNModelJoint> joints = {
            makeJoint("shoulder", -1, 0.0f, 0.0f), makeJoint("elbow", 0, 5.0f, 5.0f), makeJoint("hand", 1, 4.0f, 9.0f)
        };
        std::vector<VKNModelJointPose> poses = {joints[0].restPose, joints[1].restPose, joints[2].restPose};
        std::vector<MATH::Matrix4> jointToModel(3);
        std::vector<MATH::Matrix4> skinMatrices(3);
        const MATH::Vec3 origin(0.0f, 0.0f, 0.0f);
        const MATH::Vec3 wrist(7.0f, 0.0f, 0.0f);

        poses[1].rotation = TurnZ(90.0f);
        BuildJointMatrices(joints, poses, jointToModel, skinMatrices);
        Check("the elbow stays at 5", Near(jointToModel[1] * origin, MATH::Vec3(5.0f, 0.0f, 0.0f)));
        Check("the wrist vertex goes from (7, 0) to (5, 2)",
              Near(skinMatrices[1] * wrist, MATH::Vec3(5.0f, 2.0f, 0.0f)));
        Check("the hand follows the elbow to (5, 4)", Near(jointToModel[2] * origin, MATH::Vec3(5.0f, 4.0f, 0.0f)));

        poses[0].rotation = TurnZ(90.0f);
        BuildJointMatrices(joints, poses, jointToModel, skinMatrices);
        Check("with the shoulder turned too, the wrist goes to (-2, 5)",
              Near(skinMatrices[1] * wrist, MATH::Vec3(-2.0f, 5.0f, 0.0f)));
    }

    void CheckBrokenFiles(const std::vector<char>& good)
    {
        const std::string endsEarly = "ends too early";

        std::cout << "\n===== The wrong file =====\n";
        CheckThrows("an empty file", {}, endsEarly);
        CheckThrows("a file of another kind", With(good, 0, kBiggest), "not a .vknmodel");
        CheckThrows("version 2", With(good, kVersionAt, 2u), "version 2");
        CheckThrows("no joints", With(good, kJointCountAt, 0u), "no joints");

        std::cout << "\n===== The wrong size =====\n";
        CheckThrows("half of the file", std::vector<char>(good.begin(), good.begin() + good.size() / 2), endsEarly);
        CheckThrows("one byte missing", std::vector<char>(good.begin(), good.end() - 1), endsEarly);
        std::vector<char> longer = good;
        longer.push_back('\0');
        CheckThrows("one byte too many", longer, "1 bytes too many");

        std::cout << "\n===== Counts that are too big =====\n";
        CheckThrows("submeshes", With(good, kSubmeshCountAt, kBiggest), endsEarly);
        CheckThrows("joints", With(good, kJointCountAt, kBiggest), endsEarly);
        CheckThrows("vertices", With(good, kVertexCountAt, kBiggest), endsEarly);
        CheckThrows("indices", With(good, kIndexCountAt, kBiggest), endsEarly);
        CheckThrows("clips", With(good, kClipCountAt, kBiggest), endsEarly);
        CheckThrows("keys", With(good, kClipsAt + kClipKeyCount, kBiggest), endsEarly);

        std::cout << "\n===== Numbers that point at nothing =====\n";
        const std::size_t team = kSubmeshesAt + kSubmeshBytes;
        const std::size_t secondJoint = kJointsAt + kJointBytes;
        CheckThrows("a submesh that starts after the last index", With(good, team + kSubmeshFirstIndex, 9000u),
                    "indices that do not exist");
        CheckThrows("a submesh whose first index plus count wraps", With(good, team + kSubmeshIndexCount, kBiggest),
                    "indices that do not exist");
        CheckThrows("an index one past the last vertex",
                    With(good, kIndicesAt, static_cast<std::uint32_t>(kVertices)), "a vertex that does not exist");
        std::vector<char> badJoint = good;
        badJoint[kWeightsAt] = static_cast<char>(kJoints);
        CheckThrows("a vertex with a joint one past the last", badJoint, "a joint that does not exist");
        CheckThrows("a joint that is its own parent", With(good, secondJoint + kJointParent, 1), "before its parent");
        CheckThrows("a joint with parent -2", With(good, secondJoint + kJointParent, -2), "before its parent");

        std::cout << "\n===== Clips with no length =====\n";
        /* With the name, because a broken first clip can also make the second one look broken */
        const std::string noLength = "the clip 'idle' has no length";
        CheckThrows("1 key", With(good, kClipsAt + kClipKeyCount, 1u), noLength);
        CheckThrows("0 seconds", With(good, kClipsAt + kClipSeconds, 0.0f), noLength);
        CheckThrows("NaN seconds", With(good, kClipsAt + kClipSeconds, std::numeric_limits<float>::quiet_NaN()),
                    noLength);
    }
}

int main()
{
    CheckSampleBetweenKeys();
    CheckPosedArm();
    const std::vector<char> good = ReadBrute();
    try
    {
        const VKNModel brute = LoadModelFile(good, VKN_TEST_MODEL);
        CheckContents(brute);
        CheckRestPose(brute);
        CheckSampleOnKeys(brute);
        CheckBrokenFiles(good);
    }
    catch (const std::exception& error)
    {
        Check(std::string("the brute loads: ") + error.what(), false);
    }

    std::cout << "\n" << (failures == 0 ? Pass : Fail) << checks - failures << " of " << checks
        << " checks passed" << Reset << "\n";
    return failures == 0 ? 0 : 1;
}

/*
 * Tests for LoadModelFile, on the brute's real .vknmodel. Some checks break a copy of its bytes in memory first.
 * Built as their own program.
 *
 * They use the loader and the math library but no SDL.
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

namespace
{
    int checks = 0;
    int failures = 0;

    constexpr const char* Pass = "\x1b[1;32m";
    constexpr const char* Fail = "\x1b[1;91m";
    constexpr const char* Reset = "\x1b[0m";

    /* =============== What the brute holds =============== */
    constexpr std::size_t kParts = 2;
    constexpr std::size_t kJoints = 37;
    constexpr std::size_t kVertices = 3472;
    constexpr std::size_t kIndices = 8646;
    constexpr std::size_t kClips = 14;

    /* =============== Where its bytes are =============== */
    constexpr std::size_t kVersionAt = 4;
    constexpr std::size_t kPartCountAt = 8;
    constexpr std::size_t kJointCountAt = 12;
    constexpr std::size_t kVertexCountAt = 16;
    constexpr std::size_t kIndexCountAt = 20;
    constexpr std::size_t kClipCountAt = 24;
    constexpr std::size_t kPartsAt = 92;
    constexpr std::size_t kPartBytes = 80;
    constexpr std::size_t kJointsAt = kPartsAt + kParts * kPartBytes;
    constexpr std::size_t kJointBytes = 128;
    constexpr std::size_t kWeightsAt = kJointsAt + kJoints * kJointBytes + kVertices * sizeof(VKNModelVertex);
    constexpr std::size_t kIndicesAt = kWeightsAt + kVertices * sizeof(VKNModelVertexWeights);
    constexpr std::size_t kClipsAt = kIndicesAt + kIndices * sizeof(std::uint32_t);
    /* These count from the start of one part, joint or clip */
    constexpr std::size_t kPartFirstIndex = 72;
    constexpr std::size_t kPartIndexCount = 76;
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

        Check("2 parts", brute.parts.size() == kParts);
        if (brute.parts.size() == kParts)
        {
            const VKNModelPart& painted = brute.parts[0];
            const VKNModelPart& team = brute.parts[1];
            Check("the parts are 'painted' and 'team'", painted.name == "painted" && team.name == "team");
            Check("both parts have the texture", painted.hasTexture && team.hasTexture);
            Check("the team part is red", team.colour.x > 0.9f && team.colour.y < 0.1f && team.colour.z < 0.1f);
            Check("painted has roughness 0.82 and no metal", Near(painted.roughness, 0.82f) && Near(painted.metallic, 0.0f));
            Check("team has roughness 0.62 and a little metal", Near(team.roughness, 0.62f) && Near(team.metallic, 0.05f));
            Check("only the team part takes the team colour", !painted.usesTeamColour && team.usesTeamColour);
            Check("painted does not glow", Near(painted.emissive.x, 0.0f) && Near(painted.emissive.y, 0.0f) &&
                  Near(painted.emissive.z, 0.0f));
            Check("team glows with 20% of its colour", Near(team.emissive.x, 0.2f * team.colour.x) &&
                  Near(team.emissive.y, 0.2f * team.colour.y) && Near(team.emissive.z, 0.2f * team.colour.z));
            Check("the parts cover every index once", painted.firstIndex == 0 && team.firstIndex == painted.indexCount &&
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

    /* A joint's place in the model times its inverse bind matrix must give the identity in the rest pose. The brute then
     * looks exactly like its mesh. A parent read wrong, or a matrix with rows and columns swapped, breaks it */
    void CheckRestPose(const VKNModel& brute)
    {
        std::cout << "\n===== The rest pose moves no vertex =====\n";
        std::vector<MATH::Matrix4> inModel;
        float worst = 0.0f;
        int roots = 0;
        for (const VKNModelJoint& joint : brute.animation.joints)
        {
            const MATH::Matrix4 onParent = MATH::MMath::translate(joint.restPose.translation) *
                MATH::MMath::toMatrix4(joint.restPose.rotation);
            if (joint.parent < 0) ++roots;
            inModel.push_back(joint.parent < 0 ? onParent : inModel[joint.parent] * onParent);
            worst = std::fmax(worst, DistanceFromIdentity(inModel.back() * joint.inverseBind));
        }
        Check("one joint has no parent", roots == 1);
        Check("rest pose times inverse bind is the identity for every joint", !inModel.empty() && worst < 0.001f);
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
        CheckThrows("parts", With(good, kPartCountAt, kBiggest), endsEarly);
        CheckThrows("joints", With(good, kJointCountAt, kBiggest), endsEarly);
        CheckThrows("vertices", With(good, kVertexCountAt, kBiggest), endsEarly);
        CheckThrows("indices", With(good, kIndexCountAt, kBiggest), endsEarly);
        CheckThrows("clips", With(good, kClipCountAt, kBiggest), endsEarly);
        CheckThrows("keys", With(good, kClipsAt + kClipKeyCount, kBiggest), endsEarly);

        std::cout << "\n===== Numbers that point at nothing =====\n";
        const std::size_t team = kPartsAt + kPartBytes;
        const std::size_t secondJoint = kJointsAt + kJointBytes;
        CheckThrows("a part that starts after the last index", With(good, team + kPartFirstIndex, 9000u),
                    "indices that do not exist");
        CheckThrows("a part whose first index plus count wraps", With(good, team + kPartIndexCount, kBiggest),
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
    const std::vector<char> good = ReadBrute();
    try
    {
        const VKNModel brute = LoadModelFile(good, VKN_TEST_MODEL);
        CheckContents(brute);
        CheckRestPose(brute);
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

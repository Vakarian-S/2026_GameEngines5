#include "core/LoadVKNModel.h"

#include <cstring>
#include <stdexcept>

namespace
{
    /* =============== Constants =============== */
    constexpr std::uint32_t kVersion = 1;
    constexpr std::size_t kNameBytes = 32;
    constexpr std::size_t kTextureNameBytes = 64;

    /** Walks through the bytes of a file. Each read checks the room, copies the bytes and moves on */
    class Reader
    {
    public:
        /** @param bytes_ the whole file. It must outlive the reader */
        Reader(const std::vector<char>& bytes_, const std::string& name_) : bytes(bytes_), name(name_)
        {
        }

        /** @return how many bytes are still unread */
        [[nodiscard]] std::size_t BytesLeft() const
        {
            return bytes.size() - offset;
        }

        /** Stops the load */
        [[noreturn]] void Fail(const std::string& reason) const
        {
            throw std::runtime_error(name + ": " + reason);
        }

        /** Throws when count items of this size do not fit in the bytes that are left */
        void RequireRoom(const std::size_t count, const std::size_t size) const
        {
            if (count > BytesLeft() / size)
            {
                Fail("the file ends too early, at byte " + std::to_string(offset));
            }
        }

        /** Reads one value, such as a number or a pose */
        template <typename T>
        T ReadOne()
        {
            RequireRoom(1, sizeof(T));
            T value;
            std::memcpy(&value, bytes.data() + offset, sizeof(T));
            offset += sizeof(T);
            return value;
        }

        /** Reads count values in one copy */
        template <typename T>
        std::vector<T> ReadList(const std::size_t count)
        {
            RequireRoom(count, sizeof(T));
            std::vector<T> list(count);
            std::memcpy(list.data(), bytes.data() + offset, count * sizeof(T));
            offset += count * sizeof(T);
            return list;
        }

        /** Reads a text that takes size bytes in the file. The unused bytes at its end are zeros */
        std::string ReadText(const std::size_t size)
        {
            RequireRoom(1, size);
            std::size_t length = 0;
            while (length < size && bytes[offset + length] != '\0')
            {
                ++length;
            }
            std::string text(bytes.data() + offset, length);
            offset += size;
            return text;
        }

    private:
        const std::vector<char>& bytes;
        std::string name;
        std::size_t offset = 0;
    };

    VKNSubmesh ReadSubmesh(Reader& reader)
    {
        VKNSubmesh submesh;
        submesh.name = reader.ReadText(kNameBytes);
        submesh.colour = reader.ReadOne<MATH::Vec3>();
        submesh.hasTexture = reader.ReadOne<std::uint32_t>() != 0;
        submesh.usesTeamColour = reader.ReadOne<std::uint32_t>() != 0;
        submesh.roughness = reader.ReadOne<float>();
        submesh.metallic = reader.ReadOne<float>();
        submesh.emissive = reader.ReadOne<MATH::Vec3>();
        submesh.firstIndex = reader.ReadOne<std::uint32_t>();
        submesh.indexCount = reader.ReadOne<std::uint32_t>();
        return submesh;
    }

    VKNModelJoint ReadJoint(Reader& reader)
    {
        VKNModelJoint joint;
        joint.name = reader.ReadText(kNameBytes);
        joint.parent = reader.ReadOne<std::int32_t>();
        joint.restPose = reader.ReadOne<VKNModelJointPose>();
        joint.inverseBind = reader.ReadOne<MATH::Matrix4>();
        return joint;
    }

    VKNModelClip ReadClip(Reader& reader, const std::size_t jointCount)
    {
        VKNModelClip clip;
        clip.name = reader.ReadText(kNameBytes);
        clip.seconds = reader.ReadOne<float>();
        clip.keyCount = reader.ReadOne<std::uint32_t>();
        /* Written with a not, so a NaN fails too */
        if (!(clip.seconds > 0.0f) || clip.keyCount < 2)
        {
            reader.Fail("the clip '" + clip.name + "' has no length");
        }
        reader.RequireRoom(clip.keyCount, jointCount * sizeof(VKNModelJointPose));
        clip.poses = reader.ReadList<VKNModelJointPose>(clip.keyCount * jointCount);
        return clip;
    }

    /** Some numbers point into another list. Throws when one of them points at nothing */
    void CheckReferences(const VKNModel& model, const Reader& reader)
    {
        for (const VKNSubmesh& submesh : model.submeshes)
        {
            /* The second half subtracts, because first + count can pass the biggest uint32 */
            if (submesh.firstIndex > model.indices.size() || submesh.indexCount > model.indices.size() - submesh.firstIndex)
            {
                reader.Fail("the submesh '" + submesh.name + "' uses indices that do not exist");
            }
        }
        for (const std::uint32_t index : model.indices)
        {
            if (index >= model.vertices.size())
            {
                reader.Fail("an index names a vertex that does not exist");
            }
        }
        const std::vector<VKNModelJoint>& joints = model.animation.joints;
        for (const VKNModelVertexWeights& vertexWeights : model.weights)
        {
            for (const std::uint8_t joint : vertexWeights.joints)
            {
                if (joint >= joints.size())
                {
                    reader.Fail("a vertex names a joint that does not exist");
                }
            }
        }
        for (std::size_t i = 0; i < joints.size(); ++i)
        {
            if (joints[i].parent < -1 || joints[i].parent >= static_cast<std::int32_t>(i))
            {
                reader.Fail("the joint '" + joints[i].name + "' comes before its parent");
            }
        }
    }
}

VKNModel LoadModelFile(const std::vector<char>& bytes, const std::string& name)
{
    Reader reader(bytes, name);
    VKNModel model;

    /* =============== Header =============== */
    if (reader.ReadText(4) != "VKNM")
    {
        reader.Fail("this is not a .vknmodel file");
    }
    if (const std::uint32_t version = reader.ReadOne<std::uint32_t>(); version != kVersion)
    {
        reader.Fail("it has version " + std::to_string(version) + ", and the engine reads version " +
            std::to_string(kVersion));
    }
    const std::uint32_t submeshCount = reader.ReadOne<std::uint32_t>();
    const std::uint32_t jointCount = reader.ReadOne<std::uint32_t>();
    const std::uint32_t vertexCount = reader.ReadOne<std::uint32_t>();
    const std::uint32_t indexCount = reader.ReadOne<std::uint32_t>();
    const std::uint32_t clipCount = reader.ReadOne<std::uint32_t>();
    model.texture = reader.ReadText(kTextureNameBytes);
    if (jointCount == 0)
    {
        reader.Fail("it has no joints");
    }

    /* =============== Blocks, in file order =============== */
    for (std::uint32_t i = 0; i < submeshCount; ++i)
    {
        model.submeshes.push_back(ReadSubmesh(reader));
    }
    for (std::uint32_t i = 0; i < jointCount; ++i)
    {
        model.animation.joints.push_back(ReadJoint(reader));
    }
    model.vertices = reader.ReadList<VKNModelVertex>(vertexCount);
    model.weights = reader.ReadList<VKNModelVertexWeights>(vertexCount);
    model.indices = reader.ReadList<std::uint32_t>(indexCount);
    for (std::uint32_t i = 0; i < clipCount; ++i)
    {
        model.animation.clips.push_back(ReadClip(reader, jointCount));
    }

    /* =============== Checks =============== */
    if (reader.BytesLeft() != 0)
    {
        reader.Fail("it has " + std::to_string(reader.BytesLeft()) + " bytes too many");
    }
    CheckReferences(model, reader);
    return model;
}

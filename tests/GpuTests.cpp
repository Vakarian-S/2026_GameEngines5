/*
 * Tests for the Vulkan classes that need a real GPU: CubeMap, AssetStore's models and clips, and SkinningPass.
 *
 * A hidden SDL window gives GPUContext its surface, so the test needs a GPU and a desktop
 * session but shows nothing.
 *
 * In Debug the validation layers run, and every message they print during a check goes to a
 * captured stream. A check fails if that stream holds a [WARNING] or an [ERROR]. Release has no
 * validation layers, so there the same checks only test what the code returns and throws.
 *
 * One program, one test: it counts its own checks and returns non zero if any of them fail.
 */

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory_resource>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "core/LoadVKNModel.h"
#include "core/Paths.h"
#include "core/SkinningList.h"
#include "core/animation/Pose.h"
#include "vulkan/AssetStore.h"
#include "vulkan/Barriers.h"
#include "vulkan/Buffer.h"
#include "vulkan/ComputePipeline.h"
#include "vulkan/CubeMap.h"
#include "vulkan/GPUContext.h"
#include "vulkan/MaterialDescriptors.h"
#include "vulkan/SkinningPass.h"
#include "vulkan/TemporaryCommandBuffers.h"

namespace
{
    int checks = 0;
    int failures = 0;

    constexpr const char* Pass = "\x1b[1;32m";
    constexpr const char* Fail = "\x1b[1;91m";
    constexpr const char* Reset = "\x1b[0m";

    /** The folder that holds the test cube maps, next to the executable. */
    const std::string kCubeMapFolder = "tests/assets/cubemaps/";

    /** The brute, next to the executable. */
    const std::string kBrute = "tests/assets/models/wolf_lizard_06_brute.vknmodel";
    /** The broken copy of the brute that a check writes and removes. */
    const std::string kBrokenBrute = "tests/assets/models/broken.vknmodel";

    /* =============== Where the brute's bytes are =============== */
    constexpr std::size_t kSubmeshCountAt = 8;
    constexpr std::size_t kSubmeshesAt = 92;
    constexpr std::size_t kSubmeshBytes = 80;
    /** Counts from the start of one submesh */
    constexpr std::size_t kSubmeshHasTexture = 44;

    /** Prints one named expectation, and remembers whether it held. */
    void Check(const char* what, const bool held)
    {
        ++checks;
        if (!held) ++failures;
        std::cout << (held ? "  pass  " : "  FAIL  ") << what << "\n";
    }

    /**
     * Sends std::cerr into a string for as long as it lives, so a check can read what the
     * validation layers printed. The destructor puts std::cerr back.
     */
    class CapturedErrors
    {
    public:
        CapturedErrors() : previous(std::cerr.rdbuf(captured.rdbuf())) {}
        ~CapturedErrors() { std::cerr.rdbuf(previous); }

        CapturedErrors(const CapturedErrors&) = delete;
        CapturedErrors& operator=(const CapturedErrors&) = delete;

        /** @return true if nothing captured so far is a validation warning or error */
        bool Clean() const
        {
            const std::string text = captured.str();
            return text.find("[WARNING]") == std::string::npos && text.find("[ERROR]") == std::string::npos;
        }

        /** @return everything captured so far */
        std::string Text() const { return captured.str(); }

    private:
        std::ostringstream captured;
        std::streambuf* previous;
    };

    /**
     * Tries to load one cube map folder that should be refused.
     * @return the exception's message, or an empty string if the constructor did not throw
     */
    std::string LoadError(const GPUContext& gpuContext, const TemporaryCommandBuffers& commandBuffers,
                          const std::string& folder)
    {
        try
        {
            CubeMap cubeMap(gpuContext, commandBuffers, kCubeMapFolder + folder);
        }
        catch (const std::runtime_error& error)
        {
            return error.what();
        }
        return {};
    }

    /** Writes one number over the bytes at a place */
    void Put(std::vector<char>& bytes, const std::size_t at, const std::uint32_t value)
    {
        std::memcpy(bytes.data() + at, &value, sizeof(value));
    }

    /**
     * Writes a broken model next to the brute and tries to load it, then removes the file.
     * @return the exception's message, or an empty string if CreateModel did not throw
     */
    std::string ModelError(AssetStore& store, const std::vector<char>& bytes)
    {
        const std::string fullPath = PATHS::FromExecutable(kBrokenBrute);
        std::ofstream(fullPath, std::ios::binary).write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        std::string message;
        try
        {
            (void)store.CreateModel(kBrokenBrute);
        }
        catch (const std::runtime_error& error)
        {
            message = error.what();
        }
        std::filesystem::remove(fullPath);
        return message;
    }

    /** @return true if text contains part */
    bool Contains(const std::string& text, const std::string& part)
    {
        return text.find(part) != std::string::npos;
    }

    /* =============== Skinning =============== */
    /** One brute in one pose: a clip and how far along it is */
    struct TestPose
    {
        const char* clip;
        float progress;
    };

    /** The biggest differences between the GPU's vertices and the CPU's */
    struct VertexDifference
    {
        float position = 0.0f;
        float normal = 0.0f;
        float uv = 0.0f;
        /** How far the pose moves a vertex from its rest position. Near 0 means the check proves nothing */
        float moved = 0.0f;
    };

    /** @return the biggest difference of the three axes */
    float BiggestAxis(const MATH::Vec3& a, const MATH::Vec3& b)
    {
        return std::max({std::abs(a.x - b.x), std::abs(a.y - b.y), std::abs(a.z - b.z)});
    }

    /** Moves a point when w is 1, and only turns a direction when w is 0 */
    MATH::Vec3 Transform(const MATH::Matrix4& m, const MATH::Vec3& v, const float w)
    {
        return {m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12] * w,
                m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13] * w,
                m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] * w};
    }

    /** Adds one skin item and its matrices to the list */
    void AddSkinItem(SkinningList& list, const AssetStore& store, const ModelHandle model, const TestPose& testPose)
    {
        const ModelAsset& asset = store.GetModelLibrary().Get(model);
        const std::vector<VKNModelJoint>& joints = asset.animation->joints;
        std::vector<VKNModelJointPose> pose(joints.size());
        std::vector<MATH::Matrix4> jointToModel(joints.size());
        std::vector<MATH::Matrix4> skinMatrices(joints.size());
        SamplePose(asset.animation->clips[store.GetAnimationClip(model, testPose.clip)], testPose.progress, pose);
        BuildJointMatrices(joints, pose, jointToModel, skinMatrices);

        list.items.push_back({asset.meshHandle, static_cast<std::uint32_t>(list.skinMatrices.size())});
        list.skinMatrices.insert(list.skinMatrices.end(), skinMatrices.begin(), skinMatrices.end());
    }

    /** Runs one frame of the pass and waits for the GPU */
    void RunSkinning(SkinningPass& pass, const TemporaryCommandBuffers& commandBuffers, const std::uint32_t frameSlot,
                     const SkinningList& list, const AssetStore& store)
    {
        pass.Fill(frameSlot, list, store);
        const VkCommandBuffer commands = commandBuffers.BeginRecording();
        pass.Record(commands);
        commandBuffers.SubmitAndWait(commands);
    }

    /**
     * Reads back what the pass wrote for one skin item.
     *
     * The CPU cannot see the pass's buffer, and the engine gives it no copy flag. So skin.comp runs once more, with
     * matrices that change nothing, and writes the same vertices into a buffer that the CPU can read.
     */
    std::vector<VKNModelVertex> ReadSkinnedVertices(const GPUContext& gpuContext,
                                                    const TemporaryCommandBuffers& commandBuffers,
                                                    const ComputePipeline& pipeline, const Mesh& mesh,
                                                    const Buffer& skinnedVertices, const std::size_t jointCount)
    {
        constexpr VkMemoryPropertyFlags cpuMemory =
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        std::vector<MATH::Matrix4> unchanged(jointCount);
        for (MATH::Matrix4& matrix : unchanged)
        {
            for (int i = 0; i < 16; ++i) matrix[i] = i % 5 == 0 ? 1.0f : 0.0f;
        }
        const VkDeviceSize matrixBytes = unchanged.size() * sizeof(MATH::Matrix4);
        const Buffer matrices(gpuContext, matrixBytes, VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, cpuMemory);
        matrices.Write(unchanged.data(), matrixBytes);

        const VkDeviceSize vertexBytes = mesh.vertexCount * sizeof(VKNModelVertex);
        const Buffer output(gpuContext, vertexBytes, VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, cpuMemory);
        const SkinPushConstant pushConstant{
            .restVertices = skinnedVertices.GetDeviceAddress(),
            .weights = mesh.weightBuffer->GetDeviceAddress(),
            .skinMatrices = matrices.GetDeviceAddress(),
            .skinnedVertices = output.GetDeviceAddress(),
            .vertexCount = mesh.vertexCount
        };

        const VkCommandBuffer commands = commandBuffers.BeginRecording();
        RecordMemoryBarrier(commands, {
            .srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
            .srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
            .dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
            .dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT
        });
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline.GetPipeline());
        vkCmdPushConstants(commands, pipeline.GetLayout(), VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pushConstant),
                           &pushConstant);
        vkCmdDispatch(commands, (mesh.vertexCount + 63) / 64, 1, 1);
        RecordMemoryBarrier(commands, {
            .srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
            .srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
            .dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT,
            .dstAccessMask = VK_ACCESS_2_HOST_READ_BIT
        });
        commandBuffers.SubmitAndWait(commands);

        std::vector<VKNModelVertex> vertices(mesh.vertexCount);
        void* mapped = nullptr;
        if (vkMapMemory(gpuContext.GetDevice(), output.GetDeviceMemory(), 0, vertexBytes, 0, &mapped) != VK_SUCCESS)
        {
            throw std::runtime_error("the test could not map its output buffer");
        }
        std::memcpy(vertices.data(), mapped, vertexBytes);
        vkUnmapMemory(gpuContext.GetDevice(), output.GetDeviceMemory());
        return vertices;
    }

    /** Skins every vertex on the CPU with the item's matrices, and compares it with what the GPU wrote */
    VertexDifference CompareWithCpu(const VKNModel& model, const SkinningList& list, const std::uint32_t skinItem,
                                    const std::vector<VKNModelVertex>& gpuVertices)
    {
        VertexDifference worst;
        const MATH::Matrix4* matrices = list.skinMatrices.data() + list.items[skinItem].firstJoint;
        for (std::size_t i = 0; i < model.vertices.size(); ++i)
        {
            const VKNModelVertex& rest = model.vertices[i];
            MATH::Vec3 position(0.0f, 0.0f, 0.0f);
            MATH::Vec3 normal(0.0f, 0.0f, 0.0f);
            for (int slot = 0; slot < 4; ++slot)
            {
                const MATH::Matrix4& matrix = matrices[model.weights[i].joints[slot]];
                const float weight = static_cast<float>(model.weights[i].weights[slot]) / 255.0f;
                position = position + Transform(matrix, rest.position, 1.0f) * weight;
                normal = normal + Transform(matrix, rest.normal, 0.0f) * weight;
            }
            normal = normal * (1.0f / std::sqrt(normal.x * normal.x + normal.y * normal.y + normal.z * normal.z));

            const VKNModelVertex& gpu = gpuVertices[i];
            worst.position = std::max(worst.position, BiggestAxis(position, gpu.position));
            worst.normal = std::max(worst.normal, BiggestAxis(normal, gpu.normal));
            worst.uv = std::max({worst.uv, std::abs(rest.uv.x - gpu.uv.x), std::abs(rest.uv.y - gpu.uv.y)});
            worst.moved = std::max(worst.moved, BiggestAxis(rest.position, position));
        }
        return worst;
    }
}

int main()
{
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        std::cout << Fail << "SDL_Init failed: " << SDL_GetError() << Reset << "\n";
        return 1;
    }
    SDL_Window* window = SDL_CreateWindow("GpuTests", 64, 64, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN);
    if (window == nullptr)
    {
        std::cout << Fail << "SDL_CreateWindow failed: " << SDL_GetError() << Reset << "\n";
        SDL_Quit();
        return 1;
    }

    {
        const GPUContext gpuContext(window);
        const TemporaryCommandBuffers commandBuffers(gpuContext);

        std::cout << "\nTEST CASE: a folder of six 4x4 faces loads into a cube map\n";
        std::cout << "The image, its six layers, the cube view and the sampler build with no validation messages.\n";
        {
            CapturedErrors errors;
            bool loaded = false;
            bool handlesSet = false;
            try
            {
                const CubeMap cubeMap(gpuContext, commandBuffers, kCubeMapFolder + "good");
                loaded = true;
                handlesSet = cubeMap.GetImageView() != VK_NULL_HANDLE && cubeMap.GetSampler() != VK_NULL_HANDLE;
            }
            catch (const std::exception& error)
            {
                std::cout << "  threw: " << error.what() << "\n";
            }
            Check("the constructor returns", loaded);
            Check("the view and the sampler are set", handlesSet);
            Check("the validation layers print no warning or error", errors.Clean());
            if (!errors.Clean()) std::cout << errors.Text();
        }

        std::cout << "\nTEST CASE: a face of the wrong size is refused\n";
        std::cout << "nz.png is 8x8 and the other five are 4x4. The constructor throws and names the file.\n";
        {
            const std::string message = LoadError(gpuContext, commandBuffers, "wrong_size");
            Check("the constructor throws", !message.empty());
            Check("the message names nz.png", Contains(message, "nz.png"));
        }

        std::cout << "\nTEST CASE: a face that is not square is refused\n";
        std::cout << "py.png is 4x8. The constructor throws and names the file.\n";
        {
            const std::string message = LoadError(gpuContext, commandBuffers, "not_square");
            Check("the constructor throws", !message.empty());
            Check("the message names py.png", Contains(message, "py.png"));
        }

        std::cout << "\nTEST CASE: a missing face is refused\n";
        std::cout << "The folder has no pz.png. The constructor throws and names the file.\n";
        {
            const std::string message = LoadError(gpuContext, commandBuffers, "missing_face");
            Check("the constructor throws", !message.empty());
            Check("the message names pz.png", Contains(message, "pz.png"));
        }

        std::cout << "\nTEST CASE: a model file becomes a mesh, two materials and an animation\n";
        std::cout << "A second call with the same path returns the same handle.\n";
        {
            CapturedErrors errors;
            try
            {
                const MaterialDescriptors materialDescriptors(gpuContext);
                AssetStore store(gpuContext, commandBuffers, materialDescriptors);
                const ModelHandle bruteHandle = store.CreateModel(kBrute);
                const ModelAsset& brute = store.GetModelLibrary().Get(bruteHandle);
                const Mesh& mesh = store.GetMesh(brute.meshHandle);

                Check("the mesh has every index", mesh.indexCount == 8646);
                Check("the model has 2 submeshes", brute.submeshCount == 2);
                Check("the painted submesh starts at 0", brute.submeshes[0].firstIndex == 0 && brute.submeshes[0].indexCount == 8391);
                Check("the team submesh covers the rest", brute.submeshes[1].firstIndex == 8391 && brute.submeshes[1].indexCount == 255);
                Check("each submesh has its own material", brute.submeshes[0].material.index != brute.submeshes[1].material.index);
                Check("only the team submesh takes the team colour",
                      !brute.submeshes[0].usesTeamColour && brute.submeshes[1].usesTeamColour);
                Check("both materials have a set", store.GetMaterialSet(brute.submeshes[0].material) != VK_NULL_HANDLE &&
                      store.GetMaterialSet(brute.submeshes[1].material) != VK_NULL_HANDLE);
                Check("the animation has 37 joints and 14 clips", brute.animation != nullptr &&
                      brute.animation->joints.size() == 37 && brute.animation->clips.size() == 14);

                const std::vector<VKNModelClip>& clips = brute.animation->clips;
                bool namesMatch = true;
                for (std::uint32_t i = 0; i < clips.size(); ++i)
                {
                    namesMatch = namesMatch && store.GetAnimationClip(bruteHandle, clips[i].name) == i;
                }
                Check("each clip's name gives its place in the list", namesMatch);
                Check("idle is one of the clips", clips[store.GetAnimationClip(bruteHandle, "idle")].name == "idle");
                std::string clipError;
                try
                {
                    (void)store.GetAnimationClip(bruteHandle, "moonwalk");
                }
                catch (const std::runtime_error& error)
                {
                    clipError = error.what();
                }
                Check("a name that no clip has throws and names the clip", Contains(clipError, "moonwalk"));
                Check("the same path gives the same model", store.CreateModel(kBrute).index == bruteHandle.index);
                Check("the second call adds no mesh", store.CreateCube().index == brute.meshHandle.index + 1);
            }
            catch (const std::exception& error)
            {
                Check(error.what(), false);
            }
            Check("the validation layers print no warning or error", errors.Clean());
            if (!errors.Clean()) std::cout << errors.Text();
        }

        std::cout << "\nTEST CASE: a model the engine cannot draw is refused\n";
        std::cout << "CreateModel throws before it puts anything on the GPU.\n";
        {
            const MaterialDescriptors materialDescriptors(gpuContext);
            AssetStore store(gpuContext, commandBuffers, materialDescriptors);
            const std::vector<char> good = PATHS::ReadFile(kBrute);

            std::vector<char> noTexture = good;
            Put(noTexture, kSubmeshesAt + kSubmeshBytes + kSubmeshHasTexture, 0);
            const std::string noTextureError = ModelError(store, noTexture);
            Check("a submesh with no texture throws", !noTextureError.empty());
            Check("the message names the file and the submesh", Contains(noTextureError, kBrokenBrute) &&
                  Contains(noTextureError, "'team' has no texture"));

            /* Both submeshes a second time, so the file has 4 */
            std::vector<char> fourSubmeshes = good;
            const std::vector<char> submeshes(good.begin() + kSubmeshesAt, good.begin() + kSubmeshesAt + 2 * kSubmeshBytes);
            fourSubmeshes.insert(fourSubmeshes.begin() + kSubmeshesAt, submeshes.begin(), submeshes.end());
            Put(fourSubmeshes, kSubmeshCountAt, 4);
            Check("4 submeshes throw", Contains(ModelError(store, fourSubmeshes), "it has 4 submeshes"));

            std::vector<char> noSubmeshes = good;
            noSubmeshes.erase(noSubmeshes.begin() + kSubmeshesAt, noSubmeshes.begin() + kSubmeshesAt + 2 * kSubmeshBytes);
            Put(noSubmeshes, kSubmeshCountAt, 0);
            Check("0 submeshes throw", Contains(ModelError(store, noSubmeshes), "it has 0 submeshes"));

            Check("the store has no mesh from the refused models", store.CreateCube().index == 0);
        }

        std::cout << "\nTEST CASE: the compute shader skins a mesh like the CPU does\n";
        std::cout << "Two brutes share a mesh and play different clips. The CPU skins every vertex too, and both agree.\n";
        {
            CapturedErrors errors;
            try
            {
                const MaterialDescriptors materialDescriptors(gpuContext);
                AssetStore store(gpuContext, commandBuffers, materialDescriptors);
                const ModelHandle bruteHandle = store.CreateModel(kBrute);
                const ModelAsset& brute = store.GetModelLibrary().Get(bruteHandle);
                const std::size_t jointCount = brute.animation->joints.size();
                const Mesh& mesh = store.GetMesh(brute.meshHandle);
                const VKNModel model = LoadModelFile(PATHS::ReadFile(kBrute), kBrute);
                const ComputePipeline readPipeline(gpuContext, "shaders/skin.comp.spv", sizeof(SkinPushConstant));

                Check("the mesh knows its 3472 vertices", mesh.vertexCount == 3472);
                Check("the last group is not full, so the early stop runs", mesh.vertexCount % 64 != 0);
                Check("the brute's mesh has weights", mesh.weightBuffer != nullptr);
                Check("a cube's mesh has none", store.GetMesh(store.CreateCube()).weightBuffer == nullptr);

                SkinningPass pass(gpuContext);
                VertexDifference worst;
                float leastMoved = std::numeric_limits<float>::max();
                /* Runs the pass for these poses, and compares every brute in the list with the CPU */
                const auto compare = [&](const std::uint32_t frameSlot, const std::vector<TestPose>& poses)
                {
                    SkinningList list(std::pmr::get_default_resource());
                    for (const TestPose& pose : poses) AddSkinItem(list, store, bruteHandle, pose);
                    RunSkinning(pass, commandBuffers, frameSlot, list, store);
                    for (std::uint32_t item = 0; item < list.items.size(); ++item)
                    {
                        const VertexDifference difference = CompareWithCpu(
                            model, list, item, ReadSkinnedVertices(gpuContext, commandBuffers, readPipeline, mesh,
                                                                   pass.GetSkinnedVertices(item), jointCount));
                        worst.position = std::max(worst.position, difference.position);
                        worst.normal = std::max(worst.normal, difference.normal);
                        worst.uv = std::max(worst.uv, difference.uv);
                        leastMoved = std::min(leastMoved, difference.moved);
                    }
                };

                compare(0, {{"idle", 0.45f}, {"attack", 0.5f}});
                compare(1, {{"run", 0.8f}, {"idle", 0.1f}});
                Check("every position matches", worst.position < 1e-5f);
                Check("every normal matches", worst.normal < 1e-4f);
                Check("the UVs stay the same", worst.uv == 0.0f);
                Check("every pose really moves the mesh", leastMoved > 0.01f);
                std::cout << "  worst position " << worst.position << " m, worst normal " << worst.normal
                    << ", the calmest pose moves " << leastMoved << " m\n";

                /* Slot 0's matrix buffer has room for 4 brutes, so 6 make it grow */
                worst = {};
                compare(0, {{"idle", 0.0f}, {"idle", 0.3f}, {"run", 0.2f}, {"run", 0.6f}, {"attack", 0.3f},
                            {"attack", 0.9f}});
                Check("6 brutes still match after the matrix buffer grows",
                      worst.position < 1e-5f && worst.normal < 1e-4f);
            }
            catch (const std::exception& error)
            {
                Check(error.what(), false);
            }
            Check("the validation layers print no warning or error", errors.Clean());
            if (!errors.Clean()) std::cout << errors.Text();
        }

        std::cout << "\nTEST CASE: each skin item gets its own vertex buffer\n";
        std::cout << "The pool reuses its buffers from frame to frame, and makes a new one only when it runs out.\n";
        {
            CapturedErrors errors;
            try
            {
                const MaterialDescriptors materialDescriptors(gpuContext);
                AssetStore store(gpuContext, commandBuffers, materialDescriptors);
                const ModelHandle bruteHandle = store.CreateModel(kBrute);

                SkinningList two(std::pmr::get_default_resource());
                for (int i = 0; i < 2; ++i) AddSkinItem(two, store, bruteHandle, {"idle", 0.5f});
                SkinningList four(std::pmr::get_default_resource());
                for (int i = 0; i < 4; ++i) AddSkinItem(four, store, bruteHandle, {"idle", 0.5f});
                const SkinningList none(std::pmr::get_default_resource());

                SkinningPass pass(gpuContext);
                RunSkinning(pass, commandBuffers, 0, two, store);
                const VkBuffer first = pass.GetSkinnedVertices(0).GetBuffer();
                const VkBuffer second = pass.GetSkinnedVertices(1).GetBuffer();
                Check("two brutes get two buffers", first != second);

                bool kept = true;
                for (std::uint32_t frame = 1; frame <= 100; ++frame)
                {
                    RunSkinning(pass, commandBuffers, frame % kMaxFramesInFlight, two, store);
                    kept = kept && pass.GetSkinnedVertices(0).GetBuffer() == first &&
                        pass.GetSkinnedVertices(1).GetBuffer() == second;
                }
                Check("they keep the same buffers for 100 frames", kept);

                RunSkinning(pass, commandBuffers, 1, four, store);
                std::set<VkBuffer> buffers;
                for (std::uint32_t item = 0; item < 4; ++item)
                {
                    buffers.insert(pass.GetSkinnedVertices(item).GetBuffer());
                }
                Check("4 brutes get 4 buffers, and the first two are the old ones",
                      buffers.size() == 4 && pass.GetSkinnedVertices(0).GetBuffer() == first &&
                      pass.GetSkinnedVertices(1).GetBuffer() == second);

                RunSkinning(pass, commandBuffers, 0, none, store);
                RunSkinning(pass, commandBuffers, 1, four, store);
                std::size_t reused = 0;
                for (std::uint32_t item = 0; item < 4; ++item)
                {
                    reused += buffers.count(pass.GetSkinnedVertices(item).GetBuffer());
                }
                Check("after a frame with no brutes, 4 brutes get the same 4 buffers", reused == 4);
            }
            catch (const std::exception& error)
            {
                Check(error.what(), false);
            }
            Check("the validation layers print no warning or error", errors.Clean());
            if (!errors.Clean()) std::cout << errors.Text();
        }
    }

    SDL_DestroyWindow(window);
    SDL_Quit();

    std::cout << "\n" << (failures ? Fail : Pass)
        << checks - failures << " of " << checks << " checks passed" << Reset << "\n";

    return failures == 0 ? 0 : 1;
}

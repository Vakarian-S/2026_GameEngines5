/*
 * Tests for the Vulkan classes that need a real GPU: CubeMap, and AssetStore's models and clips.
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

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "core/LoadVKNModel.h"
#include "core/Paths.h"
#include "vulkan/AssetStore.h"
#include "vulkan/CubeMap.h"
#include "vulkan/GPUContext.h"
#include "vulkan/MaterialDescriptors.h"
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
    constexpr std::size_t kPartCountAt = 8;
    constexpr std::size_t kPartsAt = 92;
    constexpr std::size_t kPartBytes = 80;
    /** Counts from the start of one part */
    constexpr std::size_t kPartHasTexture = 44;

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
                Check("the model has 2 parts", brute.partCount == 2);
                Check("the painted part starts at 0", brute.parts[0].firstIndex == 0 && brute.parts[0].indexCount == 8391);
                Check("the team part covers the rest", brute.parts[1].firstIndex == 8391 && brute.parts[1].indexCount == 255);
                Check("each part has its own material", brute.parts[0].material.index != brute.parts[1].material.index);
                Check("only the team part takes the team colour",
                      !brute.parts[0].usesTeamColour && brute.parts[1].usesTeamColour);
                Check("both materials have a set", store.GetMaterialSet(brute.parts[0].material) != VK_NULL_HANDLE &&
                      store.GetMaterialSet(brute.parts[1].material) != VK_NULL_HANDLE);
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
            Put(noTexture, kPartsAt + kPartBytes + kPartHasTexture, 0);
            const std::string noTextureError = ModelError(store, noTexture);
            Check("a part with no texture throws", !noTextureError.empty());
            Check("the message names the file and the part", Contains(noTextureError, kBrokenBrute) &&
                  Contains(noTextureError, "'team' has no texture"));

            /* Both parts a second time, so the file has 4 */
            std::vector<char> fourParts = good;
            const std::vector<char> parts(good.begin() + kPartsAt, good.begin() + kPartsAt + 2 * kPartBytes);
            fourParts.insert(fourParts.begin() + kPartsAt, parts.begin(), parts.end());
            Put(fourParts, kPartCountAt, 4);
            Check("4 parts throw", Contains(ModelError(store, fourParts), "it has 4 parts"));

            std::vector<char> noParts = good;
            noParts.erase(noParts.begin() + kPartsAt, noParts.begin() + kPartsAt + 2 * kPartBytes);
            Put(noParts, kPartCountAt, 0);
            Check("0 parts throw", Contains(ModelError(store, noParts), "it has 0 parts"));

            Check("the store has no mesh from the refused models", store.CreateCube().index == 0);
        }
    }

    SDL_DestroyWindow(window);
    SDL_Quit();

    std::cout << "\n" << (failures ? Fail : Pass)
        << checks - failures << " of " << checks << " checks passed" << Reset << "\n";

    return failures == 0 ? 0 : 1;
}

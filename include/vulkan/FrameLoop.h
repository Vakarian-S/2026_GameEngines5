#pragma once

#include "CubeMap.h"
#include "Descriptors.h"
#include "GPUContext.h"
#include "GPUQueries.h"
#include "AssetStore.h"
#include "Swapchain.h"
#include "TopLevelAccelerationStructures.h"
#include "core/DrawList.h"
#include "core/debug/DebugLines.h"

class Pipeline;
class Buffer;
class Descriptors;
class LineBuffers;
class SkinningPass;

struct SkinningList;


/** Struct containing all the pipelines that will be used on the frameLoop,
 * If a new type of pipeline is needed, it has to be added here */
struct FramePipelines
{
    const Pipeline& meshPipeline;
    const Pipeline& linePipeline;
    const Pipeline& skyPipeline;
};


/**
 * Draws one frame per call.
 *
 * The constructor sets up the tools: a command pool, one command buffer per frame slot, and the
 * semaphores and fences that keep the CPU and the GPU in step.
 *
 * DrawFrame then runs every pass of the main loop:
 *   1. Wait for the fence of this frame slot, which the frame from two passes ago signals.
 *   2. Ask the swapchain for a free image.
 *   3. Record the commands for this frame into the slot's command buffer.
 *   4. Submit the command buffer to the graphics queue.
 *   5. Ask the present queue to show the image.
 *
 * Steps 4 and 5 only hand work over. The GPU does it later, in order, while the CPU moves on.
 */
class FrameLoop
{
public:
    /**
     * Creates the command pool, the command buffers, and the sync objects.
     * @param gpuContext_ The device and queues to work with. It must outlive this object
     * @param swapchain_ The images to draw into. It must outlive this object
     * @param topLevelAccelerationStructures_ TLAS used for ray queries.
     * @param descriptors_ The camera sets and buffers, one per frame slot. It must outlive this object
     * @param lineBuffers_ Line buffers for the debug lines
     * @param skinningPass_ Skinning pass class for the vertex bending for animation
     */
    FrameLoop(
        const GPUContext& gpuContext_,
        Swapchain& swapchain_,
        TopLevelAccelerationStructures& topLevelAccelerationStructures_,
        const Descriptors& descriptors_,
        const LineBuffers& lineBuffers_,
        SkinningPass& skinningPass_
    );

    /** Waits for the GPU to finish, then destroys the sync objects and the command pool. */
    ~FrameLoop();

    /**
     * Draws one frame: clears the next swapchain image to one colour, draws with the pipeline, and presents it.
     * @param clearColor the colour of the image is cleared to before anything is drawn
     * @param pipelines the settings to draw with
     * @param assetStore where the meshes named in drawList live
     * @param drawList what to draw: one mesh and one model matrix per item
     * @param debugLines the line vertices for this frame, copied into this slot's line buffer
     * @param skinningList the skinning items for this frame.
     * @param uniforms all the uniforms copied each frame.
     * @param sky Cubemap instance for the skybox, nullptr means no sky, showing the clear colour
     */
    void DrawFrame(
        const VkClearColorValue& clearColor,
        const FramePipelines& pipelines,
        const AssetStore& assetStore,
        const DrawList& drawList,
        const SkinningList& skinningList,
        const DebugLines& debugLines,
        const FrameUniforms& uniforms,
        const CubeMap* sky
    );

    /* Holds Vulkan handles that the destructor destroys, so no copies or moves */
    FrameLoop(const FrameLoop&) = delete;
    FrameLoop& operator=(const FrameLoop&) = delete;
    FrameLoop(FrameLoop&&) = delete;
    FrameLoop& operator=(FrameLoop&&) = delete;

    /** Sets a flag that tells the swapchain that needs to rebuild on the next DrawFrame */
    void RequestSwapchainRebuild() { swapchainNeedsRebuild = true; }

    /** @return The average time in milliseconds the mesh pass took */
    double GetMeshPassMilliseconds() { return gpuQueries.TakeAverageMilliseconds(GPUTimerName::MeshPass); }

    /** @return The average time in milliseconds the top level acceleration structure took */
    double GetTlasBuildMilliseconds() { return gpuQueries.TakeAverageMilliseconds(GPUTimerName::TlasBuild); }

private:
    /** Where the device and the two queues come from. */
    const GPUContext& gpuContext;
    /** The images this loop draws into and presents. */
    Swapchain& swapchain;
    /** Top level acceleration structures for ray queries */
    TopLevelAccelerationStructures& topLevelAccelerationStructures;
    /** The camera sets and buffers. DrawFrame writes this slot's camera and binds this slot's set. */
    const Descriptors& descriptors;
    /** Line buffers to be used for the debug pipeline */
    const LineBuffers& lineBuffers;
    /** Class for the skinning pass that will record the commands for the compute shader */
    SkinningPass& skinningPass;

    /**
     * The memory that command buffers record into. A buffer reuses this memory every frame, so
     * recording allocates nothing new. Destroying the pool frees its command buffers.
     */
    VkCommandPool commandPool = VK_NULL_HANDLE;
    /** Queries provide a mechanism to return information about the processing of a sequence of Vulkan commands */
    GPUQueries gpuQueries;
    /**
     * Which frame slot this pass uses. It picks the command buffer, the fence, and the
     * imageAvailable semaphore. It has no link to the swapchain image index.
     */
    uint32_t currentFrame = 0;
    /** Lets the Swapchain know that it needs to be rebuilt, set when the swapchain no longer fits the window
     * or when the renderer requests it. The next DrawFrame rebuilds it. */
    bool swapchainNeedsRebuild = false;
    /**
     * One list of recorded commands per frame slot. The CPU records into it, and the GPU plays
     * it back after the submit. There are two, because a buffer the GPU is still playing must
     * not be recorded again.
     */
    std::vector<VkCommandBuffer> commandBuffers;
    /**
     * "The image is free now." One per frame slot.
     * Signalled by: the acquire, once the screen has let go of the image.
     * Waited on by: the GPU, before it starts drawing.
     * Without it, the GPU could draw into an image that is still on screen.
     */
    std::vector<VkSemaphore> imageAvailableSemaphores;

    /**
     * "The drawing is done." One per swapchain image.
     * Signalled by: the GPU, when it finishes this frame's commands.
     * Waited on by: the present.
     * Without it, the screen could show a half-drawn image.
     */
    std::vector<VkSemaphore> renderFinishedSemaphores;
    /**
     * "This slot's commands are finished." One per frame slot.
     * In flight means submitted to the GPU and not finished yet.
     * Signalled by: the GPU, when it finishes this frame's commands.
     * Waited on by: the CPU, at the top of DrawFrame.
     * Without it, the CPU could record over a command buffer the GPU is still reading.
     */
    std::vector<VkFence> inFlightFences;
    /** Creates the command pool for the graphics queue family, with single buffer reset allowed. */
    void CreateCommandPool();
    /** Allocates one command buffer per frame slot from the pool. */
    void CreateCommandBuffers();
    /**
     * Creates the semaphores and the fences. The fences start signalled, so the first wait on
     * each slot returns at once.
     */
    void CreateSyncObjects();
    /** Creates one render finished semaphore per swapchain image. */
    void CreateRenderFinishedSemaphores();
    /** Destroys every render finished semaphore. */
    void DestroyRenderFinishedSemaphores();
    /**
     * Rebuilds the swapchain and the semaphores that belong to its images.
     * @return false when the window is minimized, so the caller skips the frame
     */
    bool RebuildSwapchain();


    /**
     * Records this frame's commands into the current slot's command buffer:
     *   1. Build the top level acceleration structure, which the shadow rays read.
     *   2. Change the layout of the colour and depth images so the GPU can draw into them.
     *   3. Draw every pass.
     *   4. Change the colour image's layout so it can be presented.
     *
     * @param imageIndex which swapchain image to draw into
     * @param clearColor the color the image is cleared to
     * @param pipelines the pipelines to draw with: one per pass
     * @param assetStore where the meshes named in drawList live
     * @param drawList what to draw: one mesh and one model matrix per item
     * @param lineVertexCount how many line vertices this slot's line buffer holds
     * @param drawSky Whether the recordCommandBuffer should record a skybox draw
     */
    void RecordCommandBuffer(
        uint32_t imageIndex,
        const VkClearColorValue& clearColor,
        const FramePipelines& pipelines,
        const AssetStore& assetStore,
        const DrawList& drawList,
        uint32_t lineVertexCount,
        bool drawSky
    );

    /**
     * Records the layout changes that let the GPU draw into the colour image and the depth image.
     * Both lose their old contents. Call it before RecordDrawing.
     * @param imageIndex which swapchain image to draw into
     */
    void RecordImagesForDrawing(uint32_t imageIndex);

    /**
     * Records everything between begin rendering and end rendering. It clears both images, sets the viewport
     * and the scissor, then records the mesh pass, the sky pass and the line pass.
     * Vulkan allows no compute work and no acceleration structure build in here.
     * @param imageIndex which swapchain image to draw into
     * @param clearColour the colour the image is cleared to
     * @param pipelines the pipelines to draw with: one per pass
     * @param assetStore where the meshes named in drawList live
     * @param drawList what to draw: one mesh and one model matrix per item
     * @param lineVertexCount how many line vertices this slot's line buffer holds
     * @param drawSky true records the sky pass. false leaves the clear colour as the background
     */
    void RecordDrawing(uint32_t imageIndex, const VkClearColorValue& clearColour, const FramePipelines& pipelines,
                       const AssetStore&
                       assetStore, const DrawList& drawList, uint32_t lineVertexCount, bool drawSky);


    /**
    * Records the meshes: binds the mesh pipeline and set 0, then one push and one indexed draw per item.
    * @param commandBuffer the command buffer being recorded
    * @param pipeline the mesh pipeline
    * @param assetStore where the meshes named in drawList live
    * @param drawList what to draw: one mesh and one model matrix per item
    */
    void RecordMeshPass(VkCommandBuffer commandBuffer, const Pipeline& pipeline, const AssetStore& assetStore,
                        const DrawList& drawList) const;

    /**
     * Records the debug lines: binds the line pipeline, set 0 and this slot's line buffer, then one draw for every line.
     * @param commandBuffer the command buffer being recorded
     * @param pipeline the line pipeline
     * @param vertexCount how many vertices this slot's line buffer holds. 0 records nothing
     */
    void RecordLinePass(VkCommandBuffer commandBuffer, const Pipeline& pipeline, uint32_t vertexCount) const;

    /**
     * Records the Skybox cubemap: Binds the sky pipeline
     * @param commandBuffer the command buffer being recorded
     * @param pipeline the sky pipeline
     */
    void RecordSkyPass(VkCommandBuffer commandBuffer, const Pipeline& pipeline) const;
};

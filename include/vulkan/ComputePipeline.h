#pragma once
#include "Pipeline.h"

/**
 * The settings for a pipeline used for Compute shaders
 */
class ComputePipeline
{
public:
    /**
     * Loads the shader and builds the pipeline.
     * @param gpuContext_ the device to build on. It must outlive this object
     * @param shaderFile the compiled shader, as a path next to the executable, such as "shaders/skin.comp.spv"
     * @param pushConstantSize the size in bytes of the shader's push constant block
     */
    ComputePipeline(const GPUContext& gpuContext_, const std::string& shaderFile, uint32_t pushConstantSize);
    /** Destroys the pipeline, then the pipeline layout. */
    ~ComputePipeline();

    /* Holds Vulkan handles that the destructor destroys, so no copies or moves */
    ComputePipeline(const ComputePipeline& other) = delete;
    ComputePipeline(ComputePipeline&& other) noexcept = delete;
    ComputePipeline& operator=(const ComputePipeline& other) = delete;
    ComputePipeline& operator=(ComputePipeline&& other) noexcept = delete;

    /** @return the pipeline handle, which vkCmdBindPipeline takes */
    VkPipeline GetPipeline() const { return pipeline; }
    /** @return the pipeline layout handle, which vkCmdPushConstants takes */
    VkPipelineLayout GetLayout() const { return pipelineLayout; }

private:
    /** Where the device comes from. */
    const GPUContext& gpuContext;
    /** The settings for every step of the compute pipeline. */
    VkPipeline pipeline = VK_NULL_HANDLE;
    /** The list of variables the shaders expect from outside. */
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
};

#include "vulkan/ComputePipeline.h"

#include <stdexcept>
#include <vector>

#include "core/Paths.h"

ComputePipeline::ComputePipeline(const GPUContext& gpuContext_, const std::string& shaderFile,
                                 uint32_t pushConstantSize) : gpuContext(gpuContext_)
{
    /* =============== 1. Layout =============== */
    const VkPushConstantRange pushConstantRange = {
        .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT,
        .offset = 0,
        .size = pushConstantSize
    };
    VkPipelineLayoutCreateInfo pipelineLayoutInfo = {};
    pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutInfo.pushConstantRangeCount = 1;
    pipelineLayoutInfo.pPushConstantRanges = &pushConstantRange;
    if (vkCreatePipelineLayout(gpuContext.GetDevice(), &pipelineLayoutInfo, nullptr, &pipelineLayout) != VK_SUCCESS)
    {
        throw std::runtime_error("failed to create the compute pipeline layout!");
    }
    /* =============== 2. Shader =============== */
    const std::vector<char> shaderCode = PATHS::ReadFile(shaderFile);
    VkShaderModuleCreateInfo shaderModuleCreateInfo = {};
    shaderModuleCreateInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderModuleCreateInfo.codeSize = shaderCode.size();
    shaderModuleCreateInfo.pCode = reinterpret_cast<const uint32_t*>(shaderCode.data());
    VkShaderModule shaderModule = VK_NULL_HANDLE;
    if (vkCreateShaderModule(gpuContext.GetDevice(), &shaderModuleCreateInfo, nullptr, &shaderModule) != VK_SUCCESS)
    {
        throw std::runtime_error("failed to create the compute shader module!");
    }
    /* =============== 3. Pipeline =============== */
    VkComputePipelineCreateInfo pipelineCreateInfo = {};
    pipelineCreateInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineCreateInfo.stage = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
        .stage = VK_SHADER_STAGE_COMPUTE_BIT,
        .module = shaderModule,
        .pName = "main"
    };
    pipelineCreateInfo.layout = pipelineLayout;
    const VkResult result = vkCreateComputePipelines(gpuContext.GetDevice(), VK_NULL_HANDLE, 1, &pipelineCreateInfo,
                                                     nullptr, &pipeline);
    vkDestroyShaderModule(gpuContext.GetDevice(), shaderModule, nullptr);
    if (result != VK_SUCCESS)
    {
        throw std::runtime_error("failed to create the compute pipeline!");
    }
}

ComputePipeline::~ComputePipeline()
{
    vkDestroyPipeline(gpuContext.GetDevice(), pipeline, nullptr);
    vkDestroyPipelineLayout(gpuContext.GetDevice(), pipelineLayout, nullptr);
}

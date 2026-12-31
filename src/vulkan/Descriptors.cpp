#include "vulkan/Descriptors.h"
#include "vulkan/Buffer.h"

#include <stdexcept>

Descriptors::Descriptors(const GPUContext& gpuContext_) : gpuContext(gpuContext_)
{
    CreateLayout();
    CreateDescriptorPool();
    CreateDescriptorSets();
    CreateUniformBuffers();
    PointSetsAtBuffers();
}

Descriptors::~Descriptors()
{
    /* Destroying the pool frees the sets allocated from it */
    vkDestroyDescriptorPool(gpuContext.GetDevice(), descriptorPool, nullptr);
    vkDestroyDescriptorSetLayout(gpuContext.GetDevice(), descriptorSetLayout, nullptr);
}

void Descriptors::WriteUniforms(const uint32_t frameSlot, const FrameUniforms& uniforms) const
{
    WriteCamera(frameSlot, uniforms.camera);
    WriteLights(frameSlot, uniforms.lights);
    WriteTeamColours(frameSlot, uniforms.teamColours);
}

void Descriptors::WriteCamera(const uint32_t frameSlot, const CameraUniform& camera) const
{
    uniformBuffers[kCameraRow][frameSlot]->Write(&camera, sizeof(CameraUniform));
}

void Descriptors::WriteLights(uint32_t frameSlot, const LightUniform& lights) const
{
    uniformBuffers[kLightRow][frameSlot]->Write(&lights, sizeof(LightUniform));
}

void Descriptors::WriteTeamColours(const uint32_t frameSlot, const TeamColourUniform& teamColours) const
{
    uniformBuffers[kTeamColourRow][frameSlot]->Write(&teamColours, sizeof(TeamColourUniform));
}

void Descriptors::WriteTopLevelAccelerationStructure(uint32_t frameSlot, VkAccelerationStructureKHR handle) const
{
    if (!gpuContext.SupportsRayQuery()) return;
    VkWriteDescriptorSetAccelerationStructureKHR descriptorSetAccelerationStructureKhr{};
    descriptorSetAccelerationStructureKhr.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR;
    descriptorSetAccelerationStructureKhr.accelerationStructureCount = 1;
    descriptorSetAccelerationStructureKhr.pAccelerationStructures = &handle;

    VkWriteDescriptorSet writeDescriptorSet{};
    writeDescriptorSet.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writeDescriptorSet.dstSet = descriptorSets[frameSlot];
    writeDescriptorSet.dstBinding = kTopLevelAccelerationStructureBinding;
    writeDescriptorSet.descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
    writeDescriptorSet.descriptorCount = 1;
    writeDescriptorSet.pNext = &descriptorSetAccelerationStructureKhr;

    vkUpdateDescriptorSets(gpuContext.GetDevice(), 1,
                           &writeDescriptorSet, 0, nullptr);
}

void Descriptors::WriteCubeMap(const uint32_t frameSlot, const VkImageView view, const VkSampler sampler) const
{
    VkDescriptorImageInfo descriptorImageInfo{};
    descriptorImageInfo.sampler = sampler;
    descriptorImageInfo.imageView = view;
    descriptorImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkWriteDescriptorSet writeDescriptorSet{};
    writeDescriptorSet.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writeDescriptorSet.dstSet = descriptorSets[frameSlot];
    writeDescriptorSet.dstBinding = kCubeMapBinding;
    writeDescriptorSet.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writeDescriptorSet.descriptorCount = 1;
    writeDescriptorSet.pImageInfo = &descriptorImageInfo;

    vkUpdateDescriptorSets(gpuContext.GetDevice(), 1,
                           &writeDescriptorSet, 0, nullptr);
}

/* =============== 1. Set Layout =============== */
/* The shape of a set. It says what sits at each binding number, and holds no data */
void Descriptors::CreateLayout()
{
    /* Layout Bindings: */
    /* 0 + 1: Camera, Light. 2: Ray Queries. 3: Skybox Cubemap. 4: Team Colours */
    std::array<VkDescriptorSetLayoutBinding, kUniformBindings.size() + 2> layoutBindings{};
    uint32_t bindingCount = static_cast<uint32_t>(kUniformBindings.size());
    for (uint32_t row = 0; row < kUniformBindings.size(); ++row)
    {
        /* binding is the number the shader uses: layout (set = 0, binding = N) */
        layoutBindings[row].binding = kUniformBindings[row].binding;
        /* descriptorType is the kind of thing the descriptor points at */
        layoutBindings[row].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        /* descriptorCount is more than 1 only when the shader declares an array at this binding */
        layoutBindings[row].descriptorCount = 1;
        /* stageFlags lists the shader stages that may read this binding */
        layoutBindings[row].stageFlags = kUniformBindings[row].stages;
    }

    if (gpuContext.SupportsRayQuery())
    {
        /* TLAS Setup */
        layoutBindings[bindingCount].binding = kTopLevelAccelerationStructureBinding;
        layoutBindings[bindingCount].descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        layoutBindings[bindingCount].descriptorCount = 1;
        layoutBindings[bindingCount].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        bindingCount++;
    }


    /* Cubemap Skybox Setup */
    layoutBindings[bindingCount].binding = kCubeMapBinding;
    layoutBindings[bindingCount].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    layoutBindings[bindingCount].descriptorCount = 1;
    layoutBindings[bindingCount].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindingCount++;


    VkDescriptorSetLayoutCreateInfo descriptorSetLayoutCreateInfo{};
    descriptorSetLayoutCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    descriptorSetLayoutCreateInfo.bindingCount = static_cast<uint32_t>(bindingCount);
    descriptorSetLayoutCreateInfo.pBindings = layoutBindings.data();

    if (vkCreateDescriptorSetLayout(gpuContext.GetDevice(), &descriptorSetLayoutCreateInfo, nullptr,
                                    &descriptorSetLayout) != VK_SUCCESS)
    {
        throw std::runtime_error("failed to create descriptor set layout!");
    }
}

/* =============== 2. Pool =============== */
/* The memory that sets come from. Its size is fixed here: how many sets, and how many descriptors of each type */
void Descriptors::CreateDescriptorPool()
{
    std::array<VkDescriptorPoolSize, 3> poolSizes{};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    /* Every set holds one uniform buffer descriptor per binding, and there is one set per frame slot */
    poolSizes[0].descriptorCount = static_cast<uint32_t>(kUniformBindings.size()) * kMaxFramesInFlight;
    uint32_t poolSizeCount = 1u;

    /* TLAS Pool */
    if (gpuContext.SupportsRayQuery())
    {
        poolSizes[poolSizeCount].type = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        poolSizes[poolSizeCount].descriptorCount = kMaxFramesInFlight;
        poolSizeCount++;
    }

    /* Skybox Cubemap Pool */
    poolSizes[poolSizeCount].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSizes[poolSizeCount].descriptorCount = kMaxFramesInFlight;
    poolSizeCount++;

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    /* maxSets is the number of sets that can be allocated from the pool */
    poolInfo.maxSets = kMaxFramesInFlight;
    poolInfo.poolSizeCount = poolSizeCount;
    poolInfo.pPoolSizes = poolSizes.data();

    if (vkCreateDescriptorPool(gpuContext.GetDevice(), &poolInfo, nullptr, &descriptorPool) != VK_SUCCESS)
    {
        throw std::runtime_error("failed to create descriptor pool!");
    }
}

/* =============== 3. Sets =============== */
/* One set per frame slot, each made from the same layout. After this call they exist and point at nothing */
void Descriptors::CreateDescriptorSets()
{
    /* The call wants one layout per set, so the same layout is listed once per frame slot */
    std::array<VkDescriptorSetLayout, kMaxFramesInFlight> layouts;
    layouts.fill(descriptorSetLayout);

    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = descriptorPool;
    allocInfo.descriptorSetCount = kMaxFramesInFlight;
    allocInfo.pSetLayouts = layouts.data();

    if (vkAllocateDescriptorSets(gpuContext.GetDevice(), &allocInfo, descriptorSets.data()) != VK_SUCCESS)
    {
        throw std::runtime_error("failed to allocate descriptor sets!");
    }
}

/* =============== 4. Buffers =============== */
/* The data itself. The CPU writes these every frame, so they use memory the CPU can reach */
void Descriptors::CreateUniformBuffers()
{
    for (uint32_t row = 0; row < kUniformBindings.size(); ++row)
    {
        for (std::unique_ptr<Buffer>& uniformBuffer : uniformBuffers[row])
        {
            uniformBuffer = std::make_unique<Buffer>(gpuContext, kUniformBindings[row].size,
                                                     VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                     VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        }
    }
}

/* =============== 5. Buffer Info And Write =============== */
/* Fills each set once: each binding of set i points at its row's buffer for slot i. The sets never change after this */
void Descriptors::PointSetsAtBuffers() const
{
    for (uint32_t frameSlot = 0; frameSlot < kMaxFramesInFlight; ++frameSlot)
    {
        /* The writes point into bufferInfos, so both arrays must live until vkUpdateDescriptorSets returns */
        std::array<VkDescriptorBufferInfo, kUniformBindings.size()> bufferInfos{};
        std::array<VkWriteDescriptorSet, kUniformBindings.size()> descriptorWrites{};

        for (uint32_t row = 0; row < kUniformBindings.size(); ++row)
        {
            /* Which buffer, and which bytes of it, the descriptor points at */
            bufferInfos[row].buffer = uniformBuffers[row][frameSlot]->GetBuffer();
            bufferInfos[row].offset = 0;
            bufferInfos[row].range = kUniformBindings[row].size;

            /* Which set and which binding receive that pointer */
            descriptorWrites[row].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            descriptorWrites[row].dstSet = descriptorSets[frameSlot];
            descriptorWrites[row].dstBinding = kUniformBindings[row].binding;
            descriptorWrites[row].dstArrayElement = 0;
            descriptorWrites[row].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            descriptorWrites[row].descriptorCount = 1;
            descriptorWrites[row].pBufferInfo = &bufferInfos[row];
        }

        /* One call fills every binding of this slot's set */
        vkUpdateDescriptorSets(gpuContext.GetDevice(), static_cast<uint32_t>(descriptorWrites.size()),
                               descriptorWrites.data(), 0, nullptr);
    }
}

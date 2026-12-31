#pragma once
#include "GPUContext.h"
#include "Matrix.h"
#include "core/TeamColours.h"
#include <array>
#include <memory>

class Buffer;

/* =============== Frame Uniforms =============== */
/**
 * The camera data that the vertex shader reads. The uniform block in the shader must list the
 * same fields in the same order.
 */
struct CameraUniform
{
    /** Moves the world so the camera sits at the origin. */
    MATH::Matrix4 view;
    /** Makes far things smaller, and maps depth into Vulkan's 0 to 1 range. */
    MATH::Matrix4 projection;
    /** Where the camera sits in world space. The fragment shader measures the direction to the eye from it. w is unused. */
    MATH::Vec4 position;
};

/** The most lights a frame can hold. MAX_LIGHTS in phong.frag must match. */
static constexpr uint32_t kMaxLights = 64;

/**
 * One light as the fragment shader reads it. Both fields are vec4, because the uniform buffer
 * rules start every array element on a 16-byte boundary. w is unused.
 */
struct GpuLight
{
    /** The position of the light, the xyz use the position, and the w is used for the range */
    MATH::Vec4 position;
    MATH::Vec4 color;
};

/** Every light this frame, as the fragment shader reads it. The uniform block in phong.frag lists the same fields in the same order. */
struct LightUniform
{
    /** Only the first count entries are read. */
    GpuLight lights[kMaxLights];
    /** Light that reaches every surface. Added once, not once per light. w is unused. */
    MATH::Vec4 ambient;
    /** How many entries of lights are in use, from 0 to kMaxLights. */
    uint32_t count;
    /** Fills the struct to a multiple of 16 bytes, the size the uniform buffer rules give the shader's block. */
    uint32_t padding[3];
};

/* 4 lights of 32 bytes, then ambient at byte 128, then count at byte 144, padded to 160 */
static_assert(sizeof(LightUniform) == 2080);

/** The team colour table, as phong.frag reads it. Each colour is a vec4, because every array element starts on a 16-byte boundary. w is unused. */
struct TeamColourUniform
{
    MATH::Vec4 colours[kMaxTeamColours];
};

/**
 * Holds all the frame uniforms passed to the frame
 */
struct FrameUniforms
{
    CameraUniform camera;
    LightUniform lights;
    TeamColourUniform teamColours;
};

/**
 * A shader cannot read a buffer directly. It reads through a descriptor, which is a pointer to
 * a buffer. Descriptors are grouped into sets. There is one set and one buffer per frame slot,
 * because the GPU may still read one slot's buffer while the CPU writes the other.
 */
class Descriptors
{
public:
    /**
     * Creates the set layout, the pool, the sets, and the uniform buffers.
     * @param gpuContext_ the device to build on. It must outlive this object
     */
    explicit Descriptors(const GPUContext& gpuContext_);

    /** Destroys the pool, which frees the sets, then the set layout. The buffers go after that. */
    ~Descriptors();

    /* Holds Vulkan handles that the destructor destroys, so no copies or moves */
    Descriptors(const Descriptors&) = delete;
    Descriptors& operator=(const Descriptors&) = delete;
    Descriptors(Descriptors&&) = delete;
    Descriptors& operator=(Descriptors&&) = delete;

    /** @return the shape of a set, which the pipeline layout takes */
    VkDescriptorSetLayout GetLayout() const { return descriptorSetLayout; }

    /**
    * @param frameSlot which frame slot is being recorded
    * @return the set that points at that slot's uniform buffer, which vkCmdBindDescriptorSets takes
    */
    VkDescriptorSet GetSet(const uint32_t frameSlot) const { return descriptorSets[frameSlot]; }

    /**
     * Copies all the uniform into their respective frame slot's buffer.
     * @param frameSlot which frame slot to write. The GPU must have finished that slot's last frame
     * @param uniforms all the frame uniforms
     */
    void WriteUniforms(const uint32_t frameSlot, const FrameUniforms& uniforms) const;

    /**
     * Points binding 2 of that slot’s set at the TLAS handle
     * @param frameSlot  which frame slot to write. The GPU must have finished that slot's last frame
     * @param handle handle of the TLAS to use
     */
    void WriteTopLevelAccelerationStructure(uint32_t frameSlot, VkAccelerationStructureKHR handle) const;

    /**
     * Writes the skybox cubemap into descriptor binding 3 on set 0
     * @param frameSlot current frame slot to write in, The GPU must have finished that slot's last frame
     * @param view Image view of the cubemap
     * @param sampler sampler texture of the cubemap
     */
    void WriteCubeMap(uint32_t frameSlot, VkImageView view, VkSampler sampler) const;

private:
    /** What one uniform buffer binding holds. */
    struct UniformBinding
    {
        /** The binding number the shader uses. */
        uint32_t binding;
        /** The size in bytes of the struct the shader reads at this binding. */
        VkDeviceSize size;
        /** The shader stages that read this binding. */
        VkShaderStageFlags stages;
    };

    /**
     * Every uniform buffer binding in the set. Bindings 2 and 3 are not uniform buffers, so they are not here.
     * To add a binding, add a row here and a Write function for it.
     */
    static constexpr std::array<UniformBinding, 3> kUniformBindings{
        {
            {
                .binding = 0, .size = sizeof(CameraUniform),
                .stages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT
            },
            {.binding = 1, .size = sizeof(LightUniform), .stages = VK_SHADER_STAGE_FRAGMENT_BIT},
            {.binding = 4, .size = sizeof(TeamColourUniform), .stages = VK_SHADER_STAGE_FRAGMENT_BIT}
        }
    };

    /** The row of the camera in kUniformBindings. */
    static constexpr uint32_t kCameraRow = 0;
    /** The row of the lights in kUniformBindings. */
    static constexpr uint32_t kLightRow = 1;
    /** The row of the team colours in kUniformBindings. */
    static constexpr uint32_t kTeamColourRow = 2;
    /** The binding number for our TLAS */
    static constexpr uint32_t kTopLevelAccelerationStructureBinding = 2;
    /** The binding number for the Skybox cubemap */
    static constexpr uint32_t kCubeMapBinding = 3;

    /** Where the device comes from. */
    const GPUContext& gpuContext;

    /** The shape of a set: one uniform buffer per row of kUniformBindings. It holds no data. */
    VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;

    /** The memory that the sets are allocated from. Destroying it frees them. */
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;

    /** One set per frame slot. A set holds pointers, not data: set i points at frame slot i's buffers. */
    std::array<VkDescriptorSet, kMaxFramesInFlight> descriptorSets{};

    /** One buffer per row per frame slot, in memory the CPU can write: uniformBuffers[row][frameSlot]. */
    std::array<std::array<std::unique_ptr<Buffer>, kMaxFramesInFlight>, kUniformBindings.size()> uniformBuffers;

    /** Creates the set layout. It describes a set and holds no data. */
    void CreateLayout();

    /** Creates the pool, with room for one set per frame slot and one descriptor per binding in each set. */
    void CreateDescriptorPool();

    /** Allocates one set per frame slot from the pool. The sets point at nothing yet. */
    void CreateDescriptorSets();

    /** Creates one buffer per binding per frame slot. */
    void CreateUniformBuffers();

    /** Points each set's bindings at that slot's buffers. CreateDescriptorSets and CreateUniformBuffers must run first. */
    void PointSetsAtBuffers() const;

    /**
     * Copies the camera data into one frame slot's buffer.
     * @param frameSlot which frame slot to write. The GPU must have finished that slot's last frame
     * @param camera the view and projection matrices for this frame
     */
    void WriteCamera(uint32_t frameSlot, const CameraUniform& camera) const;

    /**
    * Copies the lights into one frame slot's buffer.
    * @param frameSlot which frame slot to write. The GPU must have finished that slot's last frame
    * @param lights every light this frame, and how many there are
    */
    void WriteLights(uint32_t frameSlot, const LightUniform& lights) const;

    /**
     * Copies the team colour table into one frame slot's buffer.
     * @param frameSlot which frame slot to write. The GPU must have finished that slot's last frame
     * @param teamColours the colours for this frame
     */
    void WriteTeamColours(uint32_t frameSlot, const TeamColourUniform& teamColours) const;
};

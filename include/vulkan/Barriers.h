#pragma once
#include <vulkan/vulkan_core.h>

/** What a barrier waits for, and what waits for it. The fields have the same order as in Vulkan's barrier structs */
struct BarrierMasks
{
    /** the pipeline stage where the earlier work happens */
    VkPipelineStageFlags2 srcStageMask;
    /** how the earlier work touches the memory */
    VkAccessFlags2 srcAccessMask;
    /** the pipeline stage where the later work happens */
    VkPipelineStageFlags2 dstStageMask;
    /** how the later work touches the memory */
    VkAccessFlags2 dstAccessMask;
};

/**
 * Records one layout change for one image.
 *
 * A layout is how the GPU arranges an image's memory for one kind of use. Drawing into an
 * image and presenting it need different layouts, so the image is switched between them.
 *
 * The four masks tell the GPU what to wait for. The src pair names the earlier work that
 * must finish before the change. The dst pair names the later work that must wait for it.
 *
 * @param commandBuffer Command Buffer to apply the barrier onto
 * @param image The image to change. A swapchain image, texture image, or the depth image
 * @param aspectMask which part of the image changes: VK_IMAGE_ASPECT_COLOR_BIT or VK_IMAGE_ASPECT_DEPTH_BIT
 * @param oldLayout the layout the image is in now. UNDEFINED means its contents may be thrown away
 * @param newLayout the layout the image ends up in
 * @param masks what the layout change waits for, and what waits for it
 * @param layerCount number of array layers, cubes need 6 of them
 */
void RecordImageBarrier(VkCommandBuffer commandBuffer, VkImage image, VkImageAspectFlags aspectMask,
                        VkImageLayout oldLayout,
                        VkImageLayout newLayout, const BarrierMasks& masks, uint32_t layerCount = 1);

/**
 * Makes later work wait for earlier work, and makes what the earlier work wrote visible to it.
 *
 * It covers all memory and changes no layout, so it fits buffers and acceleration structures.
 *
 * @param commandBuffer the command buffer being recorded
 * @param masks what to wait for, and what waits for it
 */
void RecordMemoryBarrier(VkCommandBuffer commandBuffer, const BarrierMasks& masks);

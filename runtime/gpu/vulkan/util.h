#pragma once
// Small Vulkan helpers the renderer, the texture cache, the presenter and the
// display table all need.
#include <cstdint>
#include <vulkan/vulkan.h>

namespace vk::util
{
    // The first memory type `allowed` permits that has every property in `want`.
    inline uint32_t FindMemory(const VkPhysicalDeviceMemoryProperties& memory, uint32_t allowed,
                               VkMemoryPropertyFlags want)
    {
        for (uint32_t i = 0; i < memory.memoryTypeCount; i++)
            if ((allowed & (1u << i)) && (memory.memoryTypes[i].propertyFlags & want) == want)
                return i;
        return UINT32_MAX;
    }

    // The memory of a surface that is drawn into. `own` names the image it is
    // for (a dedicated allocation): NVIDIA's open driver compresses a surface in
    // the chip's own way only where its memory is for it alone, and takes
    // ordinary memory by itself where it cannot (nvk_device_memory.c). Under two
    // megabytes nothing is compressed there, and nothing is said.
    inline VkResult AllocateForSurface(VkDevice device, VkImage image, const VkMemoryRequirements& needs,
                                       uint32_t type, bool own, VkDeviceMemory* memory)
    {
        VkMemoryDedicatedAllocateInfo dedicated{ VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO };
        dedicated.image = image;
        VkMemoryAllocateInfo allocate{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
        allocate.allocationSize = needs.size;
        allocate.memoryTypeIndex = type;
        if (own && needs.size >= (2ull << 20))
        {
            allocate.pNext = &dedicated;
            const VkResult result = vkAllocateMemory(device, &allocate, nullptr, memory);
            if (result == VK_SUCCESS) return result;
            allocate.pNext = nullptr;
        }
        return vkAllocateMemory(device, &allocate, nullptr, memory);
    }

    // A layout transition of the first mip level, over every array layer.
    inline void Barrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
                        VkImageLayout from, VkImageLayout to,
                        VkAccessFlags sourceAccess, VkAccessFlags destinationAccess,
                        VkPipelineStageFlags sourceStage, VkPipelineStageFlags destinationStage)
    {
        VkImageMemoryBarrier barrier{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        barrier.srcAccessMask = sourceAccess;
        barrier.dstAccessMask = destinationAccess;
        barrier.oldLayout = from;
        barrier.newLayout = to;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange = { aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS };
        vkCmdPipelineBarrier(cmd, sourceStage, destinationStage, 0, 0, nullptr, 0, nullptr,
                             1, &barrier);
    }
}

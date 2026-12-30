#include "vulkan4xenon_gpu_device.h"

#include <float.h>
#include <stddef.h>
#include <new>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <vulkan4xenon.h>
#include <vulkan/vulkan.h>

#include "vulkan4xenon_smoke_shaders.h"
#include "xbox360_gpu_resource_registry.h"
#include "xbox360_gpu_frame_preflight.h"
#include "xsdk/log.h"

namespace {

enum {
    VULKAN4XENON_IMAGE_COUNT = 3,
    VULKAN4XENON_MAX_IMAGES = 4,
    VULKAN4XENON_FRAME_VERTEX_LIMIT = 32768
};

static const char *const INSTANCE_EXTENSIONS[] = {
    VK_KHR_SURFACE_EXTENSION_NAME,
    VK_KHR_DISPLAY_EXTENSION_NAME
};

static const char *const DEVICE_EXTENSIONS[] = {
    VK_KHR_SWAPCHAIN_EXTENSION_NAME
};

static bool finite_float(float value) {
    return value == value && value <= FLT_MAX && value >= -FLT_MAX;
}

static Xbox360GpuDevice::Result from_vk(VkResult result) {
    switch (result) {
        case VK_SUCCESS:
        case VK_SUBOPTIMAL_KHR:
            return Xbox360GpuDevice::RESULT_OK;
        case VK_ERROR_OUT_OF_HOST_MEMORY:
        case VK_ERROR_OUT_OF_DEVICE_MEMORY:
            return Xbox360GpuDevice::RESULT_OUT_OF_MEMORY;
        case VK_ERROR_DEVICE_LOST:
            return Xbox360GpuDevice::RESULT_DEVICE_LOST;
        case VK_ERROR_FEATURE_NOT_PRESENT:
        case VK_ERROR_FORMAT_NOT_SUPPORTED:
        case VK_ERROR_EXTENSION_NOT_PRESENT:
        case VK_ERROR_INCOMPATIBLE_DRIVER:
        case VK_ERROR_SURFACE_LOST_KHR:
        case VK_ERROR_OUT_OF_DATE_KHR:
            return Xbox360GpuDevice::RESULT_UNSUPPORTED;
        case VK_ERROR_INITIALIZATION_FAILED:
            return Xbox360GpuDevice::RESULT_DEVICE_LOST;
        default:
            return Xbox360GpuDevice::RESULT_SUBMISSION_FAILED;
    }
}

static uint32_t find_memory_type(const VkPhysicalDeviceMemoryProperties &properties,
        uint32_t type_bits, VkMemoryPropertyFlags required) {
    for (uint32_t i = 0; i < properties.memoryTypeCount; ++i) {
        if ((type_bits & (1u << i)) != 0u &&
                (properties.memoryTypes[i].propertyFlags & required) == required) {
            return i;
        }
    }
    return UINT32_MAX;
}

struct NativeVertexBufferResource {
    bool occupied;
    Xbox360GpuResourceRegistry::Reference reference;
    VkBuffer buffer;
    VkDeviceMemory memory;
    void *mapped;
    VkDeviceSize allocation_size;
    uint32_t vertex_count;

    NativeVertexBufferResource() : occupied(false), buffer(VK_NULL_HANDLE),
            memory(VK_NULL_HANDLE), mapped(NULL), allocation_size(0), vertex_count(0) {}
};

struct NativeIndexBufferResource {
    bool occupied;
    Xbox360GpuResourceRegistry::Reference reference;
    VkBuffer buffer;
    VkDeviceMemory memory;
    void *mapped;
    VkDeviceSize allocation_size;
    uint32_t index_count;

    NativeIndexBufferResource() : occupied(false), buffer(VK_NULL_HANDLE),
            memory(VK_NULL_HANDLE), mapped(NULL), allocation_size(0), index_count(0) {}
};


struct NativeTextureResource {
    bool occupied;
    Xbox360GpuResourceRegistry::Reference reference;
    VkImage image;
    VkDeviceMemory memory;
    VkImageView view;
    VkSampler sampler;
    VkDescriptorPool descriptor_pool;
    VkDescriptorSet descriptor_set;
    VkDeviceSize allocation_size;
    uint32_t width;
    uint32_t height;
    bool linear_filter;
    VkBuffer upload_buffer;
    VkDeviceMemory upload_memory;
    void *upload_mapped;
    VkCommandBuffer upload_command_buffer;

    NativeTextureResource() : occupied(false), image(VK_NULL_HANDLE),
            memory(VK_NULL_HANDLE), view(VK_NULL_HANDLE), sampler(VK_NULL_HANDLE),
            descriptor_pool(VK_NULL_HANDLE), descriptor_set(VK_NULL_HANDLE),
            allocation_size(0), width(0), height(0), linear_filter(false),
            upload_buffer(VK_NULL_HANDLE), upload_memory(VK_NULL_HANDLE),
            upload_mapped(NULL), upload_command_buffer(VK_NULL_HANDLE) {}
};

static void destroy_native_texture_upload(VkDevice device, VkCommandPool command_pool,
        NativeTextureResource *resource) {
    if (!resource) return;
    if (resource->upload_command_buffer != VK_NULL_HANDLE &&
            command_pool != VK_NULL_HANDLE) {
        vkFreeCommandBuffers(device, command_pool, 1, &resource->upload_command_buffer);
        resource->upload_command_buffer = VK_NULL_HANDLE;
    }
    if (resource->upload_mapped && resource->upload_memory != VK_NULL_HANDLE) {
        vkUnmapMemory(device, resource->upload_memory);
        resource->upload_mapped = NULL;
    }
    if (resource->upload_buffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(device, resource->upload_buffer, NULL);
        resource->upload_buffer = VK_NULL_HANDLE;
    }
    if (resource->upload_memory != VK_NULL_HANDLE) {
        vkFreeMemory(device, resource->upload_memory, NULL);
        resource->upload_memory = VK_NULL_HANDLE;
    }
}

static void destroy_native_texture(VkDevice device, VkCommandPool command_pool,
        NativeTextureResource *resource) {
    if (!resource) return;
    destroy_native_texture_upload(device, command_pool, resource);
    if (resource->descriptor_pool != VK_NULL_HANDLE)
        vkDestroyDescriptorPool(device, resource->descriptor_pool, NULL);
    if (resource->sampler != VK_NULL_HANDLE)
        vkDestroySampler(device, resource->sampler, NULL);
    if (resource->view != VK_NULL_HANDLE)
        vkDestroyImageView(device, resource->view, NULL);
    if (resource->image != VK_NULL_HANDLE)
        vkDestroyImage(device, resource->image, NULL);
    if (resource->memory != VK_NULL_HANDLE)
        vkFreeMemory(device, resource->memory, NULL);
    *resource = NativeTextureResource();
}

static Xbox360GpuDevice::Result allocate_native_texture_rgba8(
        VkPhysicalDevice physical_device, VkDevice device, VkQueue queue,
        VkCommandPool command_pool, VkDescriptorSetLayout descriptor_layout,
        uint32_t width, uint32_t height, const uint8_t *pixels,
        uint32_t row_stride, bool linear_filter, NativeTextureResource *out_resource) {
    if (!out_resource || !pixels || width == 0 || height == 0 ||
            width > UINT32_MAX / 4u || row_stride < width * 4u ||
            (uint64_t)row_stride * (uint64_t)height > 0xffffffffull) {
        return Xbox360GpuDevice::RESULT_INVALID_ARGUMENT;
    }
    /* The initial texture pipeline disables blending. Accept opaque RGBA8
     * only so an alpha-bearing texture cannot be misrepresented as blended. */
    for (uint32_t y = 0; y < height; ++y) {
        const uint8_t *row = pixels + (size_t)y * row_stride;
        for (uint32_t x = 0; x < width; ++x) {
            if (row[(size_t)x * 4u + 3u] != 255u)
                return Xbox360GpuDevice::RESULT_UNSUPPORTED;
        }
    }
    *out_resource = NativeTextureResource();

    VkFormatProperties format_properties;
    memset(&format_properties, 0, sizeof(format_properties));
    vkGetPhysicalDeviceFormatProperties(physical_device, VK_FORMAT_R8G8B8A8_UNORM,
            &format_properties);
    const VkFormatFeatureFlags needed_features = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
            (linear_filter ? VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT : 0u);
    if ((format_properties.optimalTilingFeatures & needed_features) != needed_features)
        return Xbox360GpuDevice::RESULT_UNSUPPORTED;

    const VkImageUsageFlags image_usage =
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VkImageFormatProperties image_properties;
    memset(&image_properties, 0, sizeof(image_properties));
    VkResult result = vkGetPhysicalDeviceImageFormatProperties(physical_device,
            VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL,
            image_usage, 0, &image_properties);
    if (result != VK_SUCCESS) return from_vk(result);
    if (width > image_properties.maxExtent.width ||
            height > image_properties.maxExtent.height ||
            image_properties.maxMipLevels < 1u ||
            image_properties.maxArrayLayers < 1u) return Xbox360GpuDevice::RESULT_UNSUPPORTED;

    VkImageCreateInfo image_info;
    memset(&image_info, 0, sizeof(image_info));
    image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_info.imageType = VK_IMAGE_TYPE_2D;
    image_info.format = VK_FORMAT_R8G8B8A8_UNORM;
    image_info.extent.width = width;
    image_info.extent.height = height;
    image_info.extent.depth = 1;
    image_info.mipLevels = 1;
    image_info.arrayLayers = 1;
    image_info.samples = VK_SAMPLE_COUNT_1_BIT;
    image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
    image_info.usage = image_usage;
    image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    result = vkCreateImage(device, &image_info, NULL, &out_resource->image);
    if (result != VK_SUCCESS) return from_vk(result);

    VkMemoryRequirements image_requirements;
    memset(&image_requirements, 0, sizeof(image_requirements));
    vkGetImageMemoryRequirements(device, out_resource->image, &image_requirements);
    VkPhysicalDeviceMemoryProperties memory_properties;
    memset(&memory_properties, 0, sizeof(memory_properties));
    vkGetPhysicalDeviceMemoryProperties(physical_device, &memory_properties);
    const uint32_t image_memory_type = find_memory_type(memory_properties,
            image_requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (image_memory_type == UINT32_MAX) {
        destroy_native_texture(device, out_resource);
        return Xbox360GpuDevice::RESULT_UNSUPPORTED;
    }

    VkMemoryAllocateInfo image_allocation;
    memset(&image_allocation, 0, sizeof(image_allocation));
    image_allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    image_allocation.allocationSize = image_requirements.size;
    image_allocation.memoryTypeIndex = image_memory_type;
    result = vkAllocateMemory(device, &image_allocation, NULL, &out_resource->memory);
    if (result != VK_SUCCESS) {
        destroy_native_texture(device, out_resource);
        return from_vk(result);
    }
    result = vkBindImageMemory(device, out_resource->image, out_resource->memory, 0);
    if (result != VK_SUCCESS) {
        destroy_native_texture(device, out_resource);
        return from_vk(result);
    }

    const VkDeviceSize staging_size = (VkDeviceSize)width * (VkDeviceSize)height * 4u;
    VkBuffer staging_buffer = VK_NULL_HANDLE;
    VkDeviceMemory staging_memory = VK_NULL_HANDLE;
    void *staging_mapped = NULL;
    VkBufferCreateInfo staging_info;
    memset(&staging_info, 0, sizeof(staging_info));
    staging_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    staging_info.size = staging_size;
    staging_info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    staging_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    result = vkCreateBuffer(device, &staging_info, NULL, &staging_buffer);
    if (result != VK_SUCCESS) {
        destroy_native_texture(device, out_resource);
        return from_vk(result);
    }
    VkMemoryRequirements staging_requirements;
    memset(&staging_requirements, 0, sizeof(staging_requirements));
    vkGetBufferMemoryRequirements(device, staging_buffer, &staging_requirements);
    const uint32_t staging_memory_type = find_memory_type(memory_properties,
            staging_requirements.memoryTypeBits,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (staging_memory_type == UINT32_MAX) {
        vkDestroyBuffer(device, staging_buffer, NULL);
        destroy_native_texture(device, out_resource);
        return Xbox360GpuDevice::RESULT_UNSUPPORTED;
    }
    VkMemoryAllocateInfo staging_allocation;
    memset(&staging_allocation, 0, sizeof(staging_allocation));
    staging_allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    staging_allocation.allocationSize = staging_requirements.size;
    staging_allocation.memoryTypeIndex = staging_memory_type;
    result = vkAllocateMemory(device, &staging_allocation, NULL, &staging_memory);
    if (result == VK_SUCCESS)
        result = vkBindBufferMemory(device, staging_buffer, staging_memory, 0);
    if (result == VK_SUCCESS)
        result = vkMapMemory(device, staging_memory, 0, staging_requirements.size,
                0, &staging_mapped);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device, staging_buffer, NULL);
        if (staging_memory != VK_NULL_HANDLE) vkFreeMemory(device, staging_memory, NULL);
        destroy_native_texture(device, out_resource);
        return from_vk(result);
    }
    for (uint32_t y = 0; y < height; ++y) {
        memcpy((uint8_t *)staging_mapped + (size_t)y * (size_t)width * 4u,
                pixels + (size_t)y * row_stride, (size_t)width * 4u);
    }

    VkCommandBufferAllocateInfo command_allocate;
    memset(&command_allocate, 0, sizeof(command_allocate));
    command_allocate.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    command_allocate.commandPool = command_pool;
    command_allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    command_allocate.commandBufferCount = 1;
    VkCommandBuffer command_buffer = VK_NULL_HANDLE;
    result = vkAllocateCommandBuffers(device, &command_allocate, &command_buffer);
    if (result != VK_SUCCESS) {
        vkUnmapMemory(device, staging_memory);
        vkDestroyBuffer(device, staging_buffer, NULL);
        if (staging_memory != VK_NULL_HANDLE) vkFreeMemory(device, staging_memory, NULL);
        destroy_native_texture(device, out_resource);
        return from_vk(result);
    }

    VkCommandBufferBeginInfo begin_info;
    memset(&begin_info, 0, sizeof(begin_info));
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    result = vkBeginCommandBuffer(command_buffer, &begin_info);
    if (result == VK_SUCCESS) {
        VkImageMemoryBarrier to_transfer;
        memset(&to_transfer, 0, sizeof(to_transfer));
        to_transfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        to_transfer.srcAccessMask = 0;
        to_transfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        to_transfer.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        to_transfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        to_transfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_transfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_transfer.image = out_resource->image;
        to_transfer.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        to_transfer.subresourceRange.levelCount = 1;
        to_transfer.subresourceRange.layerCount = 1;
        vkCmdPipelineBarrier(command_buffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &to_transfer);

        VkBufferImageCopy copy_region;
        memset(&copy_region, 0, sizeof(copy_region));
        copy_region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        copy_region.imageSubresource.layerCount = 1;
        copy_region.imageExtent.width = width;
        copy_region.imageExtent.height = height;
        copy_region.imageExtent.depth = 1;
        vkCmdCopyBufferToImage(command_buffer, staging_buffer, out_resource->image,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy_region);

        VkImageMemoryBarrier to_shader;
        memset(&to_shader, 0, sizeof(to_shader));
        to_shader.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        to_shader.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        to_shader.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        to_shader.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        to_shader.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        to_shader.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_shader.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_shader.image = out_resource->image;
        to_shader.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        to_shader.subresourceRange.levelCount = 1;
        to_shader.subresourceRange.layerCount = 1;
        vkCmdPipelineBarrier(command_buffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, NULL, 0, NULL, 1, &to_shader);
        result = vkEndCommandBuffer(command_buffer);
    }
    if (result == VK_SUCCESS) {
        VkSubmitInfo submit_info;
        memset(&submit_info, 0, sizeof(submit_info));
        submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit_info.commandBufferCount = 1;
        submit_info.pCommandBuffers = &command_buffer;
        result = vkQueueSubmit(queue, 1, &submit_info, VK_NULL_HANDLE);
    }
    if (result == VK_SUCCESS) {
        result = vkQueueWaitIdle(queue);
        if (result != VK_SUCCESS) {
            /* The copy may still reference the staging buffer and image.
             * Leave them alive for vkDestroyDevice() during shutdown; the
             * caller treats this as terminal device loss. */
            return Xbox360GpuDevice::RESULT_DEVICE_LOST;
        }
    }
    vkFreeCommandBuffers(device, command_pool, 1, &command_buffer);
    vkUnmapMemory(device, staging_memory);
    vkDestroyBuffer(device, staging_buffer, NULL);
    vkFreeMemory(device, staging_memory, NULL);
    if (result != VK_SUCCESS) {
        destroy_native_texture(device, out_resource);
        return from_vk(result);
    }

    VkImageViewCreateInfo view_info;
    memset(&view_info, 0, sizeof(view_info));
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = out_resource->image;
    view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = VK_FORMAT_R8G8B8A8_UNORM;
    view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    view_info.subresourceRange.levelCount = 1;
    view_info.subresourceRange.layerCount = 1;
    result = vkCreateImageView(device, &view_info, NULL, &out_resource->view);
    if (result != VK_SUCCESS) {
        destroy_native_texture(device, out_resource);
        return from_vk(result);
    }

    VkSamplerCreateInfo sampler_info;
    memset(&sampler_info, 0, sizeof(sampler_info));
    sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler_info.magFilter = linear_filter ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    sampler_info.minFilter = linear_filter ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_info.maxLod = 0.0f;
    result = vkCreateSampler(device, &sampler_info, NULL, &out_resource->sampler);
    if (result != VK_SUCCESS) {
        destroy_native_texture(device, out_resource);
        return from_vk(result);
    }

    VkDescriptorPoolSize pool_size;
    memset(&pool_size, 0, sizeof(pool_size));
    pool_size.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    pool_size.descriptorCount = 1;
    VkDescriptorPoolCreateInfo pool_info;
    memset(&pool_info, 0, sizeof(pool_info));
    pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool_info.maxSets = 1;
    pool_info.poolSizeCount = 1;
    pool_info.pPoolSizes = &pool_size;
    result = vkCreateDescriptorPool(device, &pool_info, NULL, &out_resource->descriptor_pool);
    if (result != VK_SUCCESS) {
        destroy_native_texture(device, out_resource);
        return from_vk(result);
    }

    VkDescriptorSetAllocateInfo set_info;
    memset(&set_info, 0, sizeof(set_info));
    set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    set_info.descriptorPool = out_resource->descriptor_pool;
    set_info.descriptorSetCount = 1;
    set_info.pSetLayouts = &descriptor_layout;
    result = vkAllocateDescriptorSets(device, &set_info, &out_resource->descriptor_set);
    if (result != VK_SUCCESS) {
        destroy_native_texture(device, out_resource);
        return from_vk(result);
    }

    VkDescriptorImageInfo image_info_descriptor;
    memset(&image_info_descriptor, 0, sizeof(image_info_descriptor));
    image_info_descriptor.sampler = out_resource->sampler;
    image_info_descriptor.imageView = out_resource->view;
    image_info_descriptor.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkWriteDescriptorSet write;
    memset(&write, 0, sizeof(write));
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = out_resource->descriptor_set;
    write.dstBinding = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &image_info_descriptor;
    vkUpdateDescriptorSets(device, 1, &write, 0, NULL);

    out_resource->allocation_size = image_requirements.size;
    out_resource->width = width;
    out_resource->height = height;
    out_resource->linear_filter = linear_filter;
    out_resource->occupied = true;
    return Xbox360GpuDevice::RESULT_OK;
}

static bool valid_index_payload(const uint32_t *indices, uint32_t count,
        uint32_t max_vertex_count) {
    if (!indices || count == 0 || count % 3u != 0u || max_vertex_count == 0) return false;
    for (uint32_t i = 0; i < count; ++i) {
        if (indices[i] >= max_vertex_count) return false;
    }
    return true;
}

static Xbox360GpuDevice::Result allocate_native_index_buffer(
        VkPhysicalDevice physical_device, VkDevice device,
        const uint32_t *indices, uint32_t index_count, uint32_t max_vertex_count,
        NativeIndexBufferResource *out_resource) {
    if (!out_resource || !valid_index_payload(indices, index_count, max_vertex_count))
        return Xbox360GpuDevice::RESULT_INVALID_ARGUMENT;
    *out_resource = NativeIndexBufferResource();

    VkBufferCreateInfo buffer_info;
    memset(&buffer_info, 0, sizeof(buffer_info));
    buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer_info.size = (VkDeviceSize)index_count * sizeof(uint32_t);
    buffer_info.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
    buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VkResult result = vkCreateBuffer(device, &buffer_info, NULL, &out_resource->buffer);
    if (result != VK_SUCCESS) return from_vk(result);

    VkMemoryRequirements requirements;
    memset(&requirements, 0, sizeof(requirements));
    vkGetBufferMemoryRequirements(device, out_resource->buffer, &requirements);
    VkPhysicalDeviceMemoryProperties memory;
    memset(&memory, 0, sizeof(memory));
    vkGetPhysicalDeviceMemoryProperties(physical_device, &memory);
    const VkMemoryPropertyFlags required =
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT |
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    const uint32_t memory_type = find_memory_type(memory, requirements.memoryTypeBits, required);
    if (memory_type == UINT32_MAX) {
        vkDestroyBuffer(device, out_resource->buffer, NULL);
        *out_resource = NativeIndexBufferResource();
        return Xbox360GpuDevice::RESULT_UNSUPPORTED;
    }

    VkMemoryAllocateInfo allocation;
    memset(&allocation, 0, sizeof(allocation));
    allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocation.allocationSize = requirements.size;
    allocation.memoryTypeIndex = memory_type;
    result = vkAllocateMemory(device, &allocation, NULL, &out_resource->memory);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device, out_resource->buffer, NULL);
        *out_resource = NativeIndexBufferResource();
        return from_vk(result);
    }
    result = vkBindBufferMemory(device, out_resource->buffer, out_resource->memory, 0);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device, out_resource->buffer, NULL);
        vkFreeMemory(device, out_resource->memory, NULL);
        *out_resource = NativeIndexBufferResource();
        return from_vk(result);
    }
    result = vkMapMemory(device, out_resource->memory, 0, requirements.size,
            0, &out_resource->mapped);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device, out_resource->buffer, NULL);
        vkFreeMemory(device, out_resource->memory, NULL);
        *out_resource = NativeIndexBufferResource();
        return from_vk(result);
    }

    memcpy(out_resource->mapped, indices, (size_t)index_count * sizeof(uint32_t));
    out_resource->allocation_size = requirements.size;
    out_resource->index_count = index_count;
    out_resource->occupied = true;
    return Xbox360GpuDevice::RESULT_OK;
}

static void destroy_native_index_buffer(VkDevice device, NativeIndexBufferResource *resource) {
    if (!resource || !resource->occupied) return;
    if (resource->mapped && resource->memory != VK_NULL_HANDLE)
        vkUnmapMemory(device, resource->memory);
    if (resource->buffer != VK_NULL_HANDLE)
        vkDestroyBuffer(device, resource->buffer, NULL);
    if (resource->memory != VK_NULL_HANDLE)
        vkFreeMemory(device, resource->memory, NULL);
    *resource = NativeIndexBufferResource();
}

static bool valid_vertex_payload(const Xbox360GpuDevice::Vertex *vertices, uint32_t count) {
    if (!vertices || count == 0 || count % 3u != 0u) return false;
    for (uint32_t i = 0; i < count; ++i) {
        for (int component = 0; component < 4; ++component) {
            if (!finite_float(vertices[i].position[component]) ||
                    !finite_float(vertices[i].color[component])) return false;
        }
        if (vertices[i].position[3] <= 0.0f ||
                vertices[i].color[0] < 0.0f || vertices[i].color[0] > 1.0f ||
                vertices[i].color[1] < 0.0f || vertices[i].color[1] > 1.0f ||
                vertices[i].color[2] < 0.0f || vertices[i].color[2] > 1.0f ||
                vertices[i].color[3] < 0.999f || vertices[i].color[3] > 1.001f) return false;
    }
    return true;
}

static Xbox360GpuDevice::Result allocate_native_vertex_buffer(
        VkPhysicalDevice physical_device, VkDevice device,
        const Xbox360GpuDevice::Vertex *vertices, uint32_t vertex_count,
        NativeVertexBufferResource *out_resource) {
    if (!out_resource || !valid_vertex_payload(vertices, vertex_count))
        return Xbox360GpuDevice::RESULT_INVALID_ARGUMENT;
    *out_resource = NativeVertexBufferResource();

    VkBufferCreateInfo buffer_info;
    memset(&buffer_info, 0, sizeof(buffer_info));
    buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer_info.size = (VkDeviceSize)vertex_count * sizeof(Xbox360GpuDevice::Vertex);
    buffer_info.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VkResult result = vkCreateBuffer(device, &buffer_info, NULL, &out_resource->buffer);
    if (result != VK_SUCCESS) return from_vk(result);

    VkMemoryRequirements requirements;
    memset(&requirements, 0, sizeof(requirements));
    vkGetBufferMemoryRequirements(device, out_resource->buffer, &requirements);
    VkPhysicalDeviceMemoryProperties memory;
    memset(&memory, 0, sizeof(memory));
    vkGetPhysicalDeviceMemoryProperties(physical_device, &memory);
    const VkMemoryPropertyFlags required =
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT |
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    const uint32_t memory_type = find_memory_type(memory, requirements.memoryTypeBits, required);
    if (memory_type == UINT32_MAX) {
        vkDestroyBuffer(device, out_resource->buffer, NULL);
        *out_resource = NativeVertexBufferResource();
        return Xbox360GpuDevice::RESULT_UNSUPPORTED;
    }

    VkMemoryAllocateInfo allocation;
    memset(&allocation, 0, sizeof(allocation));
    allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocation.allocationSize = requirements.size;
    allocation.memoryTypeIndex = memory_type;
    result = vkAllocateMemory(device, &allocation, NULL, &out_resource->memory);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device, out_resource->buffer, NULL);
        *out_resource = NativeVertexBufferResource();
        return from_vk(result);
    }
    result = vkBindBufferMemory(device, out_resource->buffer, out_resource->memory, 0);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device, out_resource->buffer, NULL);
        vkFreeMemory(device, out_resource->memory, NULL);
        *out_resource = NativeVertexBufferResource();
        return from_vk(result);
    }
    result = vkMapMemory(device, out_resource->memory, 0, requirements.size,
            0, &out_resource->mapped);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device, out_resource->buffer, NULL);
        vkFreeMemory(device, out_resource->memory, NULL);
        *out_resource = NativeVertexBufferResource();
        return from_vk(result);
    }

    memcpy(out_resource->mapped, vertices,
            (size_t)vertex_count * sizeof(Xbox360GpuDevice::Vertex));
    out_resource->allocation_size = requirements.size;
    out_resource->vertex_count = vertex_count;
    out_resource->occupied = true;
    return Xbox360GpuDevice::RESULT_OK;
}

static void destroy_native_vertex_buffer(VkDevice device,
        NativeVertexBufferResource *resource) {
    if (!resource || !resource->occupied) return;
    if (resource->mapped && resource->memory != VK_NULL_HANDLE)
        vkUnmapMemory(device, resource->memory);
    if (resource->buffer != VK_NULL_HANDLE)
        vkDestroyBuffer(device, resource->buffer, NULL);
    if (resource->memory != VK_NULL_HANDLE)
        vkFreeMemory(device, resource->memory, NULL);
    *resource = NativeVertexBufferResource();
}

static Xbox360GpuResourceRegistry::Handle to_registry_handle(
        const Xbox360GpuDevice::ResourceHandle &handle) {
    Xbox360GpuResourceRegistry::Handle converted;
    converted.slot = handle.slot;
    converted.generation = handle.generation;
    return converted;
}

static Xbox360GpuResourceRegistry::Reference to_registry_reference(
        const Xbox360GpuDevice::ResourceReference &reference) {
    Xbox360GpuResourceRegistry::Reference converted;
    converted.handle = to_registry_handle(reference.handle);
    converted.revision = reference.revision;
    return converted;
}

static Xbox360GpuDevice::ResourceReference from_registry_reference(
        const Xbox360GpuResourceRegistry::Reference &reference) {
    Xbox360GpuDevice::ResourceReference converted;
    converted.handle.slot = reference.handle.slot;
    converted.handle.generation = reference.handle.generation;
    converted.revision = reference.revision;
    return converted;
}

static Xbox360GpuDevice::Result from_registry(Xbox360GpuResourceRegistry::Result result) {
    switch (result) {
        case Xbox360GpuResourceRegistry::RESULT_OK:
            return Xbox360GpuDevice::RESULT_OK;
        case Xbox360GpuResourceRegistry::RESULT_OUT_OF_MEMORY:
        case Xbox360GpuResourceRegistry::RESULT_REGISTRY_FULL:
            return Xbox360GpuDevice::RESULT_OUT_OF_MEMORY;
        case Xbox360GpuResourceRegistry::RESULT_INVALID_STATE:
            return Xbox360GpuDevice::RESULT_INVALID_STATE;
        case Xbox360GpuResourceRegistry::RESULT_INVALID_ARGUMENT:
        case Xbox360GpuResourceRegistry::RESULT_INVALID_HANDLE:
        case Xbox360GpuResourceRegistry::RESULT_STALE_REFERENCE:
        default:
            return Xbox360GpuDevice::RESULT_INVALID_ARGUMENT;
    }
}

static void fail_frame_preflight(Xbox360GpuFramePreflight &preflight) {
    if (preflight.get_state() == Xbox360GpuFramePreflight::STATE_ACCEPTED) {
        (void)preflight.submission_failed();
    } else if (preflight.get_state() == Xbox360GpuFramePreflight::STATE_RECORDING) {
        (void)preflight.abort_frame();
    }
}

} // namespace

struct Xbox360Vulkan4xenonGpuDevice::State {
    VkInstance instance;
    VkPhysicalDevice physical_device;
    VkDevice device;
    VkQueue queue;
    VkSurfaceKHR surface;
    VkSwapchainKHR swapchain;
    uint32_t image_count;
    VkImage images[VULKAN4XENON_MAX_IMAGES];
    VkImageView color_views[VULKAN4XENON_MAX_IMAGES];
    VkFramebuffer framebuffers[VULKAN4XENON_MAX_IMAGES];

    VkImage depth_image;
    VkDeviceMemory depth_memory;
    VkImageView depth_view;

    VkRenderPass render_pass;
    VkShaderModule vertex_shader;
    VkShaderModule fragment_shader;
    VkPipelineLayout pipeline_layout;
    VkPipeline pipeline;
    VkShaderModule texture_vertex_shader;
    VkShaderModule texture_fragment_shader;
    VkDescriptorSetLayout texture_descriptor_set_layout;
    VkPipelineLayout texture_pipeline_layout;
    VkPipeline texture_pipeline;
    VkShaderModule transform_vertex_shader;
    VkDescriptorSetLayout transform_descriptor_set_layout;
    VkPipelineLayout transform_pipeline_layout;
    VkPipeline transform_pipeline;
    VkBuffer transform_uniform_buffer;
    VkDeviceMemory transform_uniform_memory;
    void *mapped_transform_uniforms;
    VkDescriptorPool transform_descriptor_pool;
    VkDescriptorSet transform_descriptor_set;
    bool transform_pipeline_ready;

    VkBuffer vertex_buffer;
    VkDeviceMemory vertex_memory;
    void *mapped_vertices;
    uint32_t vertex_capacity;
    uint64_t estimated_swapchain_bytes;
    uint64_t base_reserved_bytes;

    VkCommandPool command_pool;
    VkCommandBuffer command_buffer;
    VkSemaphore image_acquired;
    VkSemaphore render_complete;
    VkFence frame_fence;
    uint32_t image_index;

    uint32_t vertex_count;
    uint32_t clear_argb;
    bool initialized;
    bool frame_open;
    bool clear_set;
    bool frame_rejected;
    bool submission_pending;
    uint64_t submitted_fence_value;
    uint64_t completed_fence_value;
    bool frame_uses_persistent_vertex_buffer;
    uint32_t persistent_vertex_count;
    Xbox360GpuResourceRegistry::Reference frame_resource_reference;
    bool frame_uses_index_buffer;
    uint32_t persistent_index_count;
    Xbox360GpuResourceRegistry::Reference frame_index_resource_reference;
    bool frame_uses_texture;
    uint32_t textured_vertex_count;
    Xbox360GpuResourceRegistry::Reference frame_texture_reference;
    bool frame_uses_affine;
    uint32_t affine_vertex_count;
    Xbox360GpuResourceRegistry resource_registry;
    Xbox360GpuFramePreflight frame_preflight;
    NativeVertexBufferResource persistent_vertex_buffers[Xbox360GpuResourceRegistry::MAX_VERSIONS];
    NativeIndexBufferResource persistent_index_buffers[Xbox360GpuResourceRegistry::MAX_VERSIONS];
    NativeTextureResource persistent_textures[Xbox360GpuResourceRegistry::MAX_VERSIONS];

    State() :
            instance(VK_NULL_HANDLE), physical_device(VK_NULL_HANDLE),
            device(VK_NULL_HANDLE), queue(VK_NULL_HANDLE), surface(VK_NULL_HANDLE),
            swapchain(VK_NULL_HANDLE), image_count(0), depth_image(VK_NULL_HANDLE),
            depth_memory(VK_NULL_HANDLE), depth_view(VK_NULL_HANDLE),
            render_pass(VK_NULL_HANDLE), vertex_shader(VK_NULL_HANDLE),
            fragment_shader(VK_NULL_HANDLE), pipeline_layout(VK_NULL_HANDLE),
            pipeline(VK_NULL_HANDLE), texture_vertex_shader(VK_NULL_HANDLE),
            texture_fragment_shader(VK_NULL_HANDLE),
            texture_descriptor_set_layout(VK_NULL_HANDLE),
            texture_pipeline_layout(VK_NULL_HANDLE), texture_pipeline(VK_NULL_HANDLE),
            transform_vertex_shader(VK_NULL_HANDLE),
            transform_descriptor_set_layout(VK_NULL_HANDLE),
            transform_pipeline_layout(VK_NULL_HANDLE), transform_pipeline(VK_NULL_HANDLE),
            transform_uniform_buffer(VK_NULL_HANDLE), transform_uniform_memory(VK_NULL_HANDLE),
            mapped_transform_uniforms(NULL), transform_descriptor_pool(VK_NULL_HANDLE),
            transform_descriptor_set(VK_NULL_HANDLE), transform_pipeline_ready(false),
            vertex_buffer(VK_NULL_HANDLE),
            vertex_memory(VK_NULL_HANDLE), mapped_vertices(NULL), vertex_capacity(0), estimated_swapchain_bytes(0),
            base_reserved_bytes(0),
            command_pool(VK_NULL_HANDLE), command_buffer(VK_NULL_HANDLE),
            image_acquired(VK_NULL_HANDLE), render_complete(VK_NULL_HANDLE),
            frame_fence(VK_NULL_HANDLE), image_index(0), vertex_count(0),
            clear_argb(0xFF000000u), initialized(false), frame_open(false),
            clear_set(false), frame_rejected(false), submission_pending(false),
            submitted_fence_value(0), completed_fence_value(0),
            frame_uses_persistent_vertex_buffer(false), persistent_vertex_count(0),
            frame_uses_index_buffer(false), persistent_index_count(0),
            frame_uses_texture(false), textured_vertex_count(0),
            frame_uses_affine(false), affine_vertex_count(0),
            resource_registry(0) {
        memset(images, 0, sizeof(images));
        memset(color_views, 0, sizeof(color_views));
        memset(framebuffers, 0, sizeof(framebuffers));
    }
};

Xbox360Vulkan4xenonGpuDevice::Xbox360Vulkan4xenonGpuDevice() :
        state(NULL) {
}

Xbox360Vulkan4xenonGpuDevice::~Xbox360Vulkan4xenonGpuDevice() {
    shutdown();
}

int Xbox360Vulkan4xenonGpuDevice::find_native_vertex_buffer(
        const ResourceReference &reference) const {
    if (!state || !reference.is_valid()) return -1;
    for (uint32_t i = 0; i < Xbox360GpuResourceRegistry::MAX_VERSIONS; ++i) {
        const NativeVertexBufferResource &native = state->persistent_vertex_buffers[i];
        if (native.occupied &&
                native.reference.handle.slot == reference.handle.slot &&
                native.reference.handle.generation == reference.handle.generation &&
                native.reference.revision == reference.revision) return (int)i;
    }
    return -1;
}

int Xbox360Vulkan4xenonGpuDevice::find_native_index_buffer(
        const ResourceReference &reference) const {
    if (!state || !reference.is_valid()) return -1;
    for (uint32_t i = 0; i < Xbox360GpuResourceRegistry::MAX_VERSIONS; ++i) {
        const NativeIndexBufferResource &native = state->persistent_index_buffers[i];
        if (native.occupied &&
                native.reference.handle.slot == reference.handle.slot &&
                native.reference.handle.generation == reference.handle.generation &&
                native.reference.revision == reference.revision) return (int)i;
    }
    return -1;
}

int Xbox360Vulkan4xenonGpuDevice::find_native_texture(
        const ResourceReference &reference) const {
    if (!state || !reference.is_valid()) return -1;
    for (uint32_t i = 0; i < Xbox360GpuResourceRegistry::MAX_VERSIONS; ++i) {
        const NativeTextureResource &native = state->persistent_textures[i];
        if (native.occupied &&
                native.reference.handle.slot == reference.handle.slot &&
                native.reference.handle.generation == reference.handle.generation &&
                native.reference.revision == reference.revision) return (int)i;
    }
    return -1;
}

void Xbox360Vulkan4xenonGpuDevice::collect_retired_resources() {
    if (!state || state->device == VK_NULL_HANDLE) return;
    Xbox360GpuResourceRegistry::RetiredVersion retired[Xbox360GpuResourceRegistry::MAX_VERSIONS];
    const uint32_t count = state->resource_registry.collect(state->completed_fence_value,
            retired, Xbox360GpuResourceRegistry::MAX_VERSIONS);
    for (uint32_t i = 0; i < count; ++i) {
        ResourceReference reference;
        reference.handle.slot = retired[i].handle.slot;
        reference.handle.generation = retired[i].handle.generation;
        reference.revision = retired[i].revision;
        if (retired[i].kind == Xbox360GpuResourceRegistry::RESOURCE_VERTEX_BUFFER) {
            const int native_index = find_native_vertex_buffer(reference);
            if (native_index >= 0)
                destroy_native_vertex_buffer(state->device,
                        &state->persistent_vertex_buffers[(uint32_t)native_index]);
        } else if (retired[i].kind == Xbox360GpuResourceRegistry::RESOURCE_INDEX_BUFFER) {
            const int native_index = find_native_index_buffer(reference);
            if (native_index >= 0)
                destroy_native_index_buffer(state->device,
                        &state->persistent_index_buffers[(uint32_t)native_index]);
        } else if (retired[i].kind == Xbox360GpuResourceRegistry::RESOURCE_TEXTURE) {
            const int native_index = find_native_texture(reference);
            if (native_index >= 0)
                destroy_native_texture(state->device,
                        &state->persistent_textures[(uint32_t)native_index]);
        }
    }
}

void Xbox360Vulkan4xenonGpuDevice::cancel_frame_resource_pin() {
    if (!state || !state->frame_uses_persistent_vertex_buffer) return;
    (void)state->resource_registry.cancel_recording(state->frame_resource_reference);
    state->frame_uses_persistent_vertex_buffer = false;
    state->persistent_vertex_count = 0;
    state->frame_resource_reference = Xbox360GpuResourceRegistry::Reference();
    collect_retired_resources();
}

void Xbox360Vulkan4xenonGpuDevice::cancel_frame_index_pin() {
    if (!state || !state->frame_uses_index_buffer) return;
    (void)state->resource_registry.cancel_recording(state->frame_index_resource_reference);
    state->frame_uses_index_buffer = false;
    state->persistent_index_count = 0;
    state->frame_index_resource_reference = Xbox360GpuResourceRegistry::Reference();
    collect_retired_resources();
}

void Xbox360Vulkan4xenonGpuDevice::cancel_frame_texture_pin() {
    if (!state || !state->frame_uses_texture) return;
    (void)state->resource_registry.cancel_recording(state->frame_texture_reference);
    state->frame_uses_texture = false;
    state->textured_vertex_count = 0;
    state->frame_texture_reference = Xbox360GpuResourceRegistry::Reference();
    collect_retired_resources();
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::create_instance_and_surface() {
    VkApplicationInfo app;
    memset(&app, 0, sizeof(app));
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "Godot Xbox 360 Vulkan4xenon smoke";
    app.applicationVersion = 1;
    app.pEngineName = "Godot 3.5 Xbox 360";
    app.engineVersion = 1;
    app.apiVersion = VK_API_VERSION_1_0;

    VkInstanceCreateInfo instance_info;
    memset(&instance_info, 0, sizeof(instance_info));
    instance_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instance_info.pApplicationInfo = &app;
    instance_info.enabledExtensionCount =
            (uint32_t)(sizeof(INSTANCE_EXTENSIONS) / sizeof(INSTANCE_EXTENSIONS[0]));
    instance_info.ppEnabledExtensionNames = INSTANCE_EXTENSIONS;

    VkResult result = vkCreateInstance(&instance_info, NULL, &state->instance);
    if (result != VK_SUCCESS) return from_vk(result);

    uint32_t physical_count = 0;
    result = vkEnumeratePhysicalDevices(state->instance, &physical_count, NULL);
    if (result != VK_SUCCESS || physical_count == 0) {
        xsdk_log_write("vulkan4xenon adapter: no physical device (result=%d)", (int)result);
        return result == VK_SUCCESS ? RESULT_UNSUPPORTED : from_vk(result);
    }
    VkPhysicalDevice physical_devices[4];
    if (physical_count > 4) physical_count = 4;
    result = vkEnumeratePhysicalDevices(state->instance, &physical_count, physical_devices);
    if (result != VK_SUCCESS || physical_count == 0) return from_vk(result);
    state->physical_device = physical_devices[0];

    uint32_t display_count = 0;
    result = vkGetPhysicalDeviceDisplayPropertiesKHR(state->physical_device, &display_count, NULL);
    if (result != VK_SUCCESS || display_count == 0) {
        xsdk_log_write("vulkan4xenon adapter: no VK_KHR_display output (result=%d)", (int)result);
        return result == VK_SUCCESS ? RESULT_UNSUPPORTED : from_vk(result);
    }
    VkDisplayPropertiesKHR displays[8];
    if (display_count > 8) display_count = 8;
    result = vkGetPhysicalDeviceDisplayPropertiesKHR(
            state->physical_device, &display_count, displays);
    if (result != VK_SUCCESS || display_count == 0) return from_vk(result);

    uint32_t selected_display = 0;
    VkDisplayModePropertiesKHR selected_mode;
    memset(&selected_mode, 0, sizeof(selected_mode));
    bool found_mode = false;
    for (uint32_t display_index = 0; display_index < display_count && !found_mode; ++display_index) {
        uint32_t mode_count = 0;
        result = vkGetDisplayModePropertiesKHR(
                state->physical_device, displays[display_index].display, &mode_count, NULL);
        if (result != VK_SUCCESS || mode_count == 0) continue;
        VkDisplayModePropertiesKHR modes[16];
        if (mode_count > 16) mode_count = 16;
        result = vkGetDisplayModePropertiesKHR(
                state->physical_device, displays[display_index].display, &mode_count, modes);
        if (result != VK_SUCCESS) continue;
        for (uint32_t mode_index = 0; mode_index < mode_count; ++mode_index) {
            if (modes[mode_index].parameters.visibleRegion.width == config.width &&
                    modes[mode_index].parameters.visibleRegion.height == config.height) {
                selected_display = display_index;
                selected_mode = modes[mode_index];
                found_mode = true;
                break;
            }
        }
    }
    if (!found_mode) {
        xsdk_log_write("vulkan4xenon adapter: requested %ux%u display mode is unavailable",
                (unsigned)config.width, (unsigned)config.height);
        return RESULT_UNSUPPORTED;
    }

    VkDisplaySurfaceCreateInfoKHR surface_info;
    memset(&surface_info, 0, sizeof(surface_info));
    surface_info.sType = VK_STRUCTURE_TYPE_DISPLAY_SURFACE_CREATE_INFO_KHR;
    surface_info.displayMode = selected_mode.displayMode;
    surface_info.planeIndex = 0;
    surface_info.transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    surface_info.alphaMode = VK_DISPLAY_PLANE_ALPHA_OPAQUE_BIT_KHR;
    surface_info.imageExtent = selected_mode.parameters.visibleRegion;
    result = vkCreateDisplayPlaneSurfaceKHR(state->instance, &surface_info, NULL, &state->surface);
    if (result != VK_SUCCESS) {
        xsdk_log_write("vulkan4xenon adapter: display surface creation failed (%d)", (int)result);
        return from_vk(result);
    }
    (void)selected_display;
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::query_capabilities() {
    VkPhysicalDeviceProperties properties;
    memset(&properties, 0, sizeof(properties));
    vkGetPhysicalDeviceProperties(state->physical_device, &properties);

    VkPhysicalDeviceMemoryProperties memory;
    memset(&memory, 0, sizeof(memory));
    vkGetPhysicalDeviceMemoryProperties(state->physical_device, &memory);
    if (memory.memoryHeapCount == 0 || memory.memoryTypeCount == 0) return RESULT_UNSUPPORTED;
    if (properties.limits.maxColorAttachments == 0 ||
            properties.limits.maxVertexInputBindings < 1 ||
            properties.limits.maxVertexInputAttributes < 2 ||
            properties.limits.maxVertexInputBindingStride < sizeof(Vertex) ||
            properties.limits.maxVertexInputAttributeOffset < 16) {
        xsdk_log_write("vulkan4xenon adapter: device limits do not fit the two-attribute vertex layout");
        return RESULT_UNSUPPORTED;
    }

    VkQueueFamilyProperties queue_families[4];
    uint32_t queue_family_count = 4;
    vkGetPhysicalDeviceQueueFamilyProperties(
            state->physical_device, &queue_family_count, queue_families);
    if (queue_family_count == 0 ||
            (queue_families[0].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0 ||
            queue_families[0].queueCount == 0) {
        xsdk_log_write("vulkan4xenon adapter: queue family 0 is not a graphics queue");
        return RESULT_UNSUPPORTED;
    }

    const VkMemoryPropertyFlags gpu_upload_flags =
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT |
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    if (find_memory_type(memory, 0xFFFFFFFFu, gpu_upload_flags) == UINT32_MAX) {
        xsdk_log_write("vulkan4xenon adapter: no coherent host-visible device-local memory type");
        return RESULT_UNSUPPORTED;
    }

    VkFormatProperties color_format;
    memset(&color_format, 0, sizeof(color_format));
    vkGetPhysicalDeviceFormatProperties(
            state->physical_device, VK_FORMAT_B8G8R8A8_UNORM, &color_format);
    if ((color_format.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT) == 0) {
        xsdk_log_write("vulkan4xenon adapter: BGRA8 colour attachments are unsupported");
        return RESULT_UNSUPPORTED;
    }
    VkFormatProperties depth_format;
    memset(&depth_format, 0, sizeof(depth_format));
    vkGetPhysicalDeviceFormatProperties(
            state->physical_device, VK_FORMAT_D24_UNORM_S8_UINT, &depth_format);
    if ((depth_format.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) == 0) {
        xsdk_log_write("vulkan4xenon adapter: D24S8 depth attachments are unsupported");
        return RESULT_UNSUPPORTED;
    }

    VkBool32 present_support = VK_FALSE;
    VkResult result = vkGetPhysicalDeviceSurfaceSupportKHR(
            state->physical_device, 0, state->surface, &present_support);
    if (result != VK_SUCCESS || !present_support) return result == VK_SUCCESS ?
            RESULT_UNSUPPORTED : from_vk(result);

    VkSurfaceCapabilitiesKHR surface_caps;
    memset(&surface_caps, 0, sizeof(surface_caps));
    result = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
            state->physical_device, state->surface, &surface_caps);
    if (result != VK_SUCCESS) return from_vk(result);
    if ((surface_caps.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == 0 ||
            (surface_caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) == 0 ||
            (surface_caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR) == 0 ||
            config.width < surface_caps.minImageExtent.width ||
            config.width > surface_caps.maxImageExtent.width ||
            config.height < surface_caps.minImageExtent.height ||
            config.height > surface_caps.maxImageExtent.height ||
            (surface_caps.currentExtent.width != UINT32_MAX &&
             surface_caps.currentExtent.width != config.width) ||
            (surface_caps.currentExtent.height != UINT32_MAX &&
             surface_caps.currentExtent.height != config.height) ||
            surface_caps.minImageCount > VULKAN4XENON_IMAGE_COUNT ||
            (surface_caps.maxImageCount != 0 && surface_caps.maxImageCount < VULKAN4XENON_IMAGE_COUNT) ||
            surface_caps.maxImageArrayLayers < 1) {
        xsdk_log_write("vulkan4xenon adapter: display surface does not support the required swapchain");
        return RESULT_UNSUPPORTED;
    }

    uint32_t format_count = 0;
    result = vkGetPhysicalDeviceSurfaceFormatsKHR(
            state->physical_device, state->surface, &format_count, NULL);
    if (result != VK_SUCCESS || format_count == 0) return result == VK_SUCCESS ?
            RESULT_UNSUPPORTED : from_vk(result);
    VkSurfaceFormatKHR formats[16];
    if (format_count > 16) format_count = 16;
    result = vkGetPhysicalDeviceSurfaceFormatsKHR(
            state->physical_device, state->surface, &format_count, formats);
    if (result != VK_SUCCESS) return from_vk(result);
    bool bgra_supported = false;
    for (uint32_t i = 0; i < format_count; ++i) {
        if (formats[i].format == VK_FORMAT_B8G8R8A8_UNORM &&
                formats[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            bgra_supported = true;
            break;
        }
    }
    if (!bgra_supported) return RESULT_UNSUPPORTED;

    uint32_t present_mode_count = 0;
    result = vkGetPhysicalDeviceSurfacePresentModesKHR(
            state->physical_device, state->surface, &present_mode_count, NULL);
    if (result != VK_SUCCESS || present_mode_count == 0) return result == VK_SUCCESS ?
            RESULT_UNSUPPORTED : from_vk(result);
    VkPresentModeKHR present_modes[8];
    if (present_mode_count > 8) present_mode_count = 8;
    result = vkGetPhysicalDeviceSurfacePresentModesKHR(
            state->physical_device, state->surface, &present_mode_count, present_modes);
    if (result != VK_SUCCESS) return from_vk(result);
    bool fifo_supported = false;
    for (uint32_t i = 0; i < present_mode_count; ++i)
        if (present_modes[i] == VK_PRESENT_MODE_FIFO_KHR) fifo_supported = true;
    if (!fifo_supported) return RESULT_UNSUPPORTED;

    bool sampled_rgba8_supported = false;
    VkFormatProperties sampled_format;
    memset(&sampled_format, 0, sizeof(sampled_format));
    vkGetPhysicalDeviceFormatProperties(
            state->physical_device, VK_FORMAT_R8G8B8A8_UNORM, &sampled_format);
    const VkFormatFeatureFlags sampled_format_features =
            VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    if ((sampled_format.optimalTilingFeatures & sampled_format_features) ==
            sampled_format_features &&
            properties.limits.maxPerStageDescriptorSamplers >= 1 &&
            properties.limits.maxPerStageDescriptorSampledImages >= 1 &&
            properties.limits.maxDescriptorSetSamplers >= 1 &&
            properties.limits.maxDescriptorSetSampledImages >= 1) {
        VkImageFormatProperties sampled_image_properties;
        memset(&sampled_image_properties, 0, sizeof(sampled_image_properties));
        const VkResult sampled_image_result = vkGetPhysicalDeviceImageFormatProperties(
                state->physical_device, VK_FORMAT_R8G8B8A8_UNORM,
                VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL,
                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                0, &sampled_image_properties);
        sampled_rgba8_supported = sampled_image_result == VK_SUCCESS;
    }

    const VkMemoryPropertyFlags uniform_memory_flags =
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    VkFormatProperties affine_position_format;
    VkFormatProperties affine_index_format;
    memset(&affine_position_format, 0, sizeof(affine_position_format));
    memset(&affine_index_format, 0, sizeof(affine_index_format));
    vkGetPhysicalDeviceFormatProperties(state->physical_device,
            VK_FORMAT_R32G32B32A32_SFLOAT, &affine_position_format);
    vkGetPhysicalDeviceFormatProperties(state->physical_device,
            VK_FORMAT_R32_SFLOAT, &affine_index_format);
    const bool affine_vertex_formats_supported =
            (affine_position_format.bufferFeatures & VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT) != 0 &&
            (affine_index_format.bufferFeatures & VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT) != 0;
    const bool affine_supported =
            properties.limits.maxUniformBufferRange >= 256u &&
            properties.limits.maxPerStageDescriptorUniformBuffers >= 1u &&
            properties.limits.maxDescriptorSetUniformBuffers >= 1u &&
            properties.limits.maxVertexInputAttributes >= 3u &&
            properties.limits.maxVertexInputBindingStride >= sizeof(TransformVertex) &&
            properties.limits.maxVertexInputAttributeOffset >= 16u &&
            affine_vertex_formats_supported &&
            find_memory_type(memory, 0xFFFFFFFFu, uniform_memory_flags) != UINT32_MAX;

    uint64_t heap_bytes = memory.memoryHeaps[0].size;
    if (heap_bytes > UINT32_MAX) heap_bytes = UINT32_MAX;
    capabilities.feature_mask = FEATURE_OPAQUE_TRIANGLES | FEATURE_DEPTH_TEST |
            FEATURE_PERSISTENT_VERTEX_BUFFERS | FEATURE_INDEXED_TRIANGLES;
    if (affine_supported) capabilities.feature_mask |= FEATURE_AFFINE_TRANSFORMS;
    if (sampled_rgba8_supported) {
        capabilities.feature_mask |= FEATURE_RGBA8_TEXTURES | FEATURE_TEXTURED_TRIANGLES;
    }
    capabilities.max_width = properties.limits.maxImageDimension2D;
    capabilities.max_height = properties.limits.maxImageDimension2D;
    capabilities.max_frame_vertices = VULKAN4XENON_FRAME_VERTEX_LIMIT;
    capabilities.max_color_attachments = properties.limits.maxColorAttachments;
    if (capabilities.max_color_attachments > 1) capabilities.max_color_attachments = 1;
    capabilities.max_memory_budget_bytes = (uint32_t)heap_bytes;
    capabilities.presentation = true;
    capabilities.fifo_present = true;
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::create_device_and_swapchain() {
    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queue_info;
    memset(&queue_info, 0, sizeof(queue_info));
    queue_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue_info.queueFamilyIndex = 0;
    queue_info.queueCount = 1;
    queue_info.pQueuePriorities = &priority;

    VkDeviceCreateInfo device_info;
    memset(&device_info, 0, sizeof(device_info));
    device_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    device_info.queueCreateInfoCount = 1;
    device_info.pQueueCreateInfos = &queue_info;
    device_info.enabledExtensionCount =
            (uint32_t)(sizeof(DEVICE_EXTENSIONS) / sizeof(DEVICE_EXTENSIONS[0]));
    device_info.ppEnabledExtensionNames = DEVICE_EXTENSIONS;
    VkResult result = vkCreateDevice(state->physical_device, &device_info, NULL, &state->device);
    if (result != VK_SUCCESS) return from_vk(result);
    vkGetDeviceQueue(state->device, 0, 0, &state->queue);
    if (state->queue == VK_NULL_HANDLE) return RESULT_DEVICE_LOST;

    VkSwapchainCreateInfoKHR swapchain_info;
    memset(&swapchain_info, 0, sizeof(swapchain_info));
    swapchain_info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    swapchain_info.surface = state->surface;
    swapchain_info.minImageCount = VULKAN4XENON_IMAGE_COUNT;
    swapchain_info.imageFormat = VK_FORMAT_B8G8R8A8_UNORM;
    swapchain_info.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    swapchain_info.imageExtent.width = config.width;
    swapchain_info.imageExtent.height = config.height;
    swapchain_info.imageArrayLayers = 1;
    swapchain_info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    swapchain_info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    swapchain_info.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    swapchain_info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    swapchain_info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    swapchain_info.clipped = VK_TRUE;
    result = vkCreateSwapchainKHR(state->device, &swapchain_info, NULL, &state->swapchain);
    if (result != VK_SUCCESS) return from_vk(result);

    state->image_count = VULKAN4XENON_MAX_IMAGES;
    result = vkGetSwapchainImagesKHR(
            state->device, state->swapchain, &state->image_count, state->images);
    if (result != VK_SUCCESS) return from_vk(result);
    if (state->image_count < 2 || state->image_count > VULKAN4XENON_MAX_IMAGES)
        return RESULT_UNSUPPORTED;
    state->estimated_swapchain_bytes = (uint64_t)config.width *
            (uint64_t)config.height * 4u * (uint64_t)state->image_count;

    for (uint32_t i = 0; i < state->image_count; ++i) {
        VkImageViewCreateInfo view;
        memset(&view, 0, sizeof(view));
        view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        view.image = state->images[i];
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = VK_FORMAT_B8G8R8A8_UNORM;
        view.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        view.subresourceRange.baseMipLevel = 0;
        view.subresourceRange.levelCount = 1;
        view.subresourceRange.baseArrayLayer = 0;
        view.subresourceRange.layerCount = 1;
        result = vkCreateImageView(state->device, &view, NULL, &state->color_views[i]);
        if (result != VK_SUCCESS) return from_vk(result);
    }
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::create_render_resources() {
    const VkMemoryPropertyFlags gpu_memory_flags =
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT |
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    VkImageCreateInfo depth_info;
    memset(&depth_info, 0, sizeof(depth_info));
    depth_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    depth_info.imageType = VK_IMAGE_TYPE_2D;
    depth_info.format = VK_FORMAT_D24_UNORM_S8_UINT;
    depth_info.extent.width = config.width;
    depth_info.extent.height = config.height;
    depth_info.extent.depth = 1;
    depth_info.mipLevels = 1;
    depth_info.arrayLayers = 1;
    depth_info.samples = VK_SAMPLE_COUNT_1_BIT;
    depth_info.tiling = VK_IMAGE_TILING_OPTIMAL;
    depth_info.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    depth_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    depth_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkResult result = vkCreateImage(state->device, &depth_info, NULL, &state->depth_image);
    if (result != VK_SUCCESS) return from_vk(result);

    VkMemoryRequirements depth_requirements;
    memset(&depth_requirements, 0, sizeof(depth_requirements));
    vkGetImageMemoryRequirements(state->device, state->depth_image, &depth_requirements);
    VkPhysicalDeviceMemoryProperties memory;
    memset(&memory, 0, sizeof(memory));
    vkGetPhysicalDeviceMemoryProperties(state->physical_device, &memory);
    const uint64_t required_budget = state->estimated_swapchain_bytes +
            (uint64_t)depth_requirements.size +
            required_vertex_bytes(config.max_frame_vertices);
    if (required_budget > config.memory_budget_bytes) {
        xsdk_log_write("vulkan4xenon adapter: target/vertex resources need %llu bytes, budget is %u",
                (unsigned long long)required_budget, (unsigned)config.memory_budget_bytes);
        return RESULT_OUT_OF_MEMORY;
    }
    const uint32_t depth_memory_type = find_memory_type(
            memory, depth_requirements.memoryTypeBits, gpu_memory_flags);
    if (depth_memory_type == UINT32_MAX) return RESULT_UNSUPPORTED;
    VkMemoryAllocateInfo depth_allocate;
    memset(&depth_allocate, 0, sizeof(depth_allocate));
    depth_allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    depth_allocate.allocationSize = depth_requirements.size;
    depth_allocate.memoryTypeIndex = depth_memory_type;
    result = vkAllocateMemory(state->device, &depth_allocate, NULL, &state->depth_memory);
    if (result != VK_SUCCESS) return from_vk(result);
    result = vkBindImageMemory(state->device, state->depth_image, state->depth_memory, 0);
    if (result != VK_SUCCESS) return from_vk(result);

    VkImageViewCreateInfo depth_view;
    memset(&depth_view, 0, sizeof(depth_view));
    depth_view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    depth_view.image = state->depth_image;
    depth_view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    depth_view.format = VK_FORMAT_D24_UNORM_S8_UINT;
    depth_view.subresourceRange.aspectMask =
            VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
    depth_view.subresourceRange.levelCount = 1;
    depth_view.subresourceRange.layerCount = 1;
    result = vkCreateImageView(state->device, &depth_view, NULL, &state->depth_view);
    if (result != VK_SUCCESS) return from_vk(result);

    VkAttachmentDescription attachments[2];
    memset(attachments, 0, sizeof(attachments));
    attachments[0].format = VK_FORMAT_B8G8R8A8_UNORM;
    attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachments[0].finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    attachments[1].format = VK_FORMAT_D24_UNORM_S8_UINT;
    attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkAttachmentReference color_ref = { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkAttachmentReference depth_ref = { 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
    VkSubpassDescription subpass;
    memset(&subpass, 0, sizeof(subpass));
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color_ref;
    subpass.pDepthStencilAttachment = &depth_ref;

    VkRenderPassCreateInfo render_pass_info;
    memset(&render_pass_info, 0, sizeof(render_pass_info));
    render_pass_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    render_pass_info.attachmentCount = 2;
    render_pass_info.pAttachments = attachments;
    render_pass_info.subpassCount = 1;
    render_pass_info.pSubpasses = &subpass;
    result = vkCreateRenderPass(state->device, &render_pass_info, NULL, &state->render_pass);
    if (result != VK_SUCCESS) return from_vk(result);

    for (uint32_t i = 0; i < state->image_count; ++i) {
        VkImageView views[2] = { state->color_views[i], state->depth_view };
        VkFramebufferCreateInfo framebuffer_info;
        memset(&framebuffer_info, 0, sizeof(framebuffer_info));
        framebuffer_info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        framebuffer_info.renderPass = state->render_pass;
        framebuffer_info.attachmentCount = 2;
        framebuffer_info.pAttachments = views;
        framebuffer_info.width = config.width;
        framebuffer_info.height = config.height;
        framebuffer_info.layers = 1;
        result = vkCreateFramebuffer(
                state->device, &framebuffer_info, NULL, &state->framebuffers[i]);
        if (result != VK_SUCCESS) return from_vk(result);
    }

    VkBufferCreateInfo buffer_info;
    memset(&buffer_info, 0, sizeof(buffer_info));
    buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer_info.size = required_vertex_bytes(config.max_frame_vertices);
    buffer_info.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    result = vkCreateBuffer(state->device, &buffer_info, NULL, &state->vertex_buffer);
    if (result != VK_SUCCESS) return from_vk(result);
    VkMemoryRequirements buffer_requirements;
    memset(&buffer_requirements, 0, sizeof(buffer_requirements));
    vkGetBufferMemoryRequirements(state->device, state->vertex_buffer, &buffer_requirements);
    const uint64_t actual_budget = state->estimated_swapchain_bytes +
            (uint64_t)depth_requirements.size + (uint64_t)buffer_requirements.size;
    if (actual_budget > config.memory_budget_bytes) return RESULT_OUT_OF_MEMORY;
    state->base_reserved_bytes = actual_budget;
    if (state->resource_registry.set_budget(
            (uint64_t)config.memory_budget_bytes - actual_budget) !=
            Xbox360GpuResourceRegistry::RESULT_OK) return RESULT_INVALID_STATE;
    const uint32_t buffer_memory_type = find_memory_type(
            memory, buffer_requirements.memoryTypeBits, gpu_memory_flags);
    if (buffer_memory_type == UINT32_MAX) return RESULT_UNSUPPORTED;
    VkMemoryAllocateInfo buffer_allocate;
    memset(&buffer_allocate, 0, sizeof(buffer_allocate));
    buffer_allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    buffer_allocate.allocationSize = buffer_requirements.size;
    buffer_allocate.memoryTypeIndex = buffer_memory_type;
    result = vkAllocateMemory(state->device, &buffer_allocate, NULL, &state->vertex_memory);
    if (result != VK_SUCCESS) return from_vk(result);
    result = vkBindBufferMemory(state->device, state->vertex_buffer, state->vertex_memory, 0);
    if (result != VK_SUCCESS) return from_vk(result);
    result = vkMapMemory(state->device, state->vertex_memory, 0, buffer_allocate.allocationSize,
            0, &state->mapped_vertices);
    if (result != VK_SUCCESS) return from_vk(result);
    state->vertex_capacity = config.max_frame_vertices;

    VkShaderModuleCreateInfo shader_info;
    memset(&shader_info, 0, sizeof(shader_info));
    shader_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shader_info.codeSize = XBOX360_V4X_TRIANGLE_VERT_SPIRV_BYTES;
    shader_info.pCode = xbox360_v4x_triangle_vert_spirv;
    result = vkCreateShaderModule(state->device, &shader_info, NULL, &state->vertex_shader);
    if (result != VK_SUCCESS) return from_vk(result);
    shader_info.codeSize = XBOX360_V4X_TRIANGLE_FRAG_SPIRV_BYTES;
    shader_info.pCode = xbox360_v4x_triangle_frag_spirv;
    result = vkCreateShaderModule(state->device, &shader_info, NULL, &state->fragment_shader);
    if (result != VK_SUCCESS) return from_vk(result);

    VkPipelineLayoutCreateInfo layout_info;
    memset(&layout_info, 0, sizeof(layout_info));
    layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    result = vkCreatePipelineLayout(state->device, &layout_info, NULL, &state->pipeline_layout);
    if (result != VK_SUCCESS) return from_vk(result);

    VkPipelineShaderStageCreateInfo stages[2];
    memset(stages, 0, sizeof(stages));
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = state->vertex_shader;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = state->fragment_shader;
    stages[1].pName = "main";

    VkVertexInputBindingDescription binding;
    binding.binding = 0;
    binding.stride = sizeof(Vertex);
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    VkVertexInputAttributeDescription attributes[2];
    memset(attributes, 0, sizeof(attributes));
    attributes[0].location = 0;
    attributes[0].binding = 0;
    attributes[0].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attributes[0].offset = (uint32_t)offsetof(Vertex, position);
    attributes[1].location = 1;
    attributes[1].binding = 0;
    attributes[1].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attributes[1].offset = (uint32_t)offsetof(Vertex, color);

    VkPipelineVertexInputStateCreateInfo vertex_input;
    memset(&vertex_input, 0, sizeof(vertex_input));
    vertex_input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertex_input.vertexBindingDescriptionCount = 1;
    vertex_input.pVertexBindingDescriptions = &binding;
    vertex_input.vertexAttributeDescriptionCount = 2;
    vertex_input.pVertexAttributeDescriptions = attributes;

    VkPipelineInputAssemblyStateCreateInfo assembly;
    memset(&assembly, 0, sizeof(assembly));
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkViewport viewport;
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = (float)config.width;
    viewport.height = (float)config.height;
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    VkRect2D scissor;
    scissor.offset.x = 0;
    scissor.offset.y = 0;
    scissor.extent.width = config.width;
    scissor.extent.height = config.height;
    VkPipelineViewportStateCreateInfo viewport_state;
    memset(&viewport_state, 0, sizeof(viewport_state));
    viewport_state.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport_state.viewportCount = 1;
    viewport_state.pViewports = &viewport;
    viewport_state.scissorCount = 1;
    viewport_state.pScissors = &scissor;

    VkPipelineRasterizationStateCreateInfo raster;
    memset(&raster, 0, sizeof(raster));
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.depthClampEnable = VK_FALSE;
    raster.rasterizerDiscardEnable = VK_FALSE;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisample;
    memset(&multisample, 0, sizeof(multisample));
    multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo depth_state;
    memset(&depth_state, 0, sizeof(depth_state));
    depth_state.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depth_state.depthTestEnable = VK_TRUE;
    depth_state.depthWriteEnable = VK_TRUE;
    depth_state.depthCompareOp = VK_COMPARE_OP_LESS;
    depth_state.depthBoundsTestEnable = VK_FALSE;
    depth_state.stencilTestEnable = VK_FALSE;
    depth_state.minDepthBounds = 0.0f;
    depth_state.maxDepthBounds = 1.0f;

    VkPipelineColorBlendAttachmentState blend_attachment;
    memset(&blend_attachment, 0, sizeof(blend_attachment));
    blend_attachment.blendEnable = VK_FALSE;
    blend_attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
            VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blend;
    memset(&blend, 0, sizeof(blend));
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 1;
    blend.pAttachments = &blend_attachment;

    VkGraphicsPipelineCreateInfo pipeline_info;
    memset(&pipeline_info, 0, sizeof(pipeline_info));
    pipeline_info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipeline_info.stageCount = 2;
    pipeline_info.pStages = stages;
    pipeline_info.pVertexInputState = &vertex_input;
    pipeline_info.pInputAssemblyState = &assembly;
    pipeline_info.pViewportState = &viewport_state;
    pipeline_info.pRasterizationState = &raster;
    pipeline_info.pMultisampleState = &multisample;
    pipeline_info.pDepthStencilState = &depth_state;
    pipeline_info.pColorBlendState = &blend;
    pipeline_info.layout = state->pipeline_layout;
    pipeline_info.renderPass = state->render_pass;
    pipeline_info.subpass = 0;
    pipeline_info.basePipelineIndex = -1;
    result = vkCreateGraphicsPipelines(
            state->device, VK_NULL_HANDLE, 1, &pipeline_info, NULL, &state->pipeline);
    if (result != VK_SUCCESS) return from_vk(result);

    if ((capabilities.feature_mask & FEATURE_TEXTURED_TRIANGLES) != 0) {
    VkDescriptorSetLayoutBinding texture_binding_layout;
    memset(&texture_binding_layout, 0, sizeof(texture_binding_layout));
    texture_binding_layout.binding = 0;
    texture_binding_layout.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    texture_binding_layout.descriptorCount = 1;
    texture_binding_layout.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo texture_set_layout_info;
    memset(&texture_set_layout_info, 0, sizeof(texture_set_layout_info));
    texture_set_layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    texture_set_layout_info.bindingCount = 1;
    texture_set_layout_info.pBindings = &texture_binding_layout;
    result = vkCreateDescriptorSetLayout(state->device, &texture_set_layout_info,
            NULL, &state->texture_descriptor_set_layout);
    if (result != VK_SUCCESS) return from_vk(result);

    VkPipelineLayoutCreateInfo texture_layout_info;
    memset(&texture_layout_info, 0, sizeof(texture_layout_info));
    texture_layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    texture_layout_info.setLayoutCount = 1;
    texture_layout_info.pSetLayouts = &state->texture_descriptor_set_layout;
    result = vkCreatePipelineLayout(state->device, &texture_layout_info,
            NULL, &state->texture_pipeline_layout);
    if (result != VK_SUCCESS) return from_vk(result);

    VkShaderModuleCreateInfo texture_shader_info;
    memset(&texture_shader_info, 0, sizeof(texture_shader_info));
    texture_shader_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    texture_shader_info.codeSize = XBOX360_V4X_TEXTURE_VERT_SPIRV_BYTES;
    texture_shader_info.pCode = xbox360_v4x_texture_vert_spirv;
    result = vkCreateShaderModule(state->device, &texture_shader_info,
            NULL, &state->texture_vertex_shader);
    if (result != VK_SUCCESS) return from_vk(result);
    texture_shader_info.codeSize = XBOX360_V4X_TEXTURE_FRAG_SPIRV_BYTES;
    texture_shader_info.pCode = xbox360_v4x_texture_frag_spirv;
    result = vkCreateShaderModule(state->device, &texture_shader_info,
            NULL, &state->texture_fragment_shader);
    if (result != VK_SUCCESS) return from_vk(result);

    VkPipelineShaderStageCreateInfo texture_stages[2];
    memset(texture_stages, 0, sizeof(texture_stages));
    texture_stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    texture_stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    texture_stages[0].module = state->texture_vertex_shader;
    texture_stages[0].pName = "main";
    texture_stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    texture_stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    texture_stages[1].module = state->texture_fragment_shader;
    texture_stages[1].pName = "main";

    VkVertexInputBindingDescription texture_vertex_binding;
    texture_vertex_binding.binding = 0;
    texture_vertex_binding.stride = sizeof(TextureVertex);
    texture_vertex_binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    VkVertexInputAttributeDescription texture_attributes[2];
    memset(texture_attributes, 0, sizeof(texture_attributes));
    texture_attributes[0].location = 0;
    texture_attributes[0].binding = 0;
    texture_attributes[0].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    texture_attributes[0].offset = (uint32_t)offsetof(TextureVertex, position);
    texture_attributes[1].location = 1;
    texture_attributes[1].binding = 0;
    texture_attributes[1].format = VK_FORMAT_R32G32_SFLOAT;
    texture_attributes[1].offset = (uint32_t)offsetof(TextureVertex, uv);
    VkPipelineVertexInputStateCreateInfo texture_vertex_input;
    memset(&texture_vertex_input, 0, sizeof(texture_vertex_input));
    texture_vertex_input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    texture_vertex_input.vertexBindingDescriptionCount = 1;
    texture_vertex_input.pVertexBindingDescriptions = &texture_vertex_binding;
    texture_vertex_input.vertexAttributeDescriptionCount = 2;
    texture_vertex_input.pVertexAttributeDescriptions = texture_attributes;

    VkGraphicsPipelineCreateInfo texture_pipeline_info = pipeline_info;
    texture_pipeline_info.pStages = texture_stages;
    texture_pipeline_info.pVertexInputState = &texture_vertex_input;
    texture_pipeline_info.layout = state->texture_pipeline_layout;
    result = vkCreateGraphicsPipelines(state->device, VK_NULL_HANDLE, 1,
            &texture_pipeline_info, NULL, &state->texture_pipeline);
    if (result != VK_SUCCESS) return from_vk(result);
    }

    if ((capabilities.feature_mask & FEATURE_AFFINE_TRANSFORMS) != 0) {
        enum { AFFINE_UNIFORM_BYTES = 256 };

        VkBufferCreateInfo uniform_buffer_info;
        memset(&uniform_buffer_info, 0, sizeof(uniform_buffer_info));
        uniform_buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        uniform_buffer_info.size = AFFINE_UNIFORM_BYTES;
        uniform_buffer_info.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
        uniform_buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        result = vkCreateBuffer(state->device, &uniform_buffer_info, NULL,
                &state->transform_uniform_buffer);
        if (result != VK_SUCCESS) return from_vk(result);

        VkMemoryRequirements uniform_requirements;
        memset(&uniform_requirements, 0, sizeof(uniform_requirements));
        vkGetBufferMemoryRequirements(state->device, state->transform_uniform_buffer,
                &uniform_requirements);
        VkPhysicalDeviceMemoryProperties uniform_memory_properties;
        memset(&uniform_memory_properties, 0, sizeof(uniform_memory_properties));
        vkGetPhysicalDeviceMemoryProperties(state->physical_device,
                &uniform_memory_properties);
        const uint32_t uniform_memory_type = find_memory_type(uniform_memory_properties,
                uniform_requirements.memoryTypeBits,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        if (uniform_memory_type == UINT32_MAX) return RESULT_UNSUPPORTED;
        if (state->base_reserved_bytes > config.memory_budget_bytes ||
                uniform_requirements.size > config.memory_budget_bytes - state->base_reserved_bytes)
            return RESULT_OUT_OF_MEMORY;

        VkMemoryAllocateInfo uniform_allocation;
        memset(&uniform_allocation, 0, sizeof(uniform_allocation));
        uniform_allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        uniform_allocation.allocationSize = uniform_requirements.size;
        uniform_allocation.memoryTypeIndex = uniform_memory_type;
        result = vkAllocateMemory(state->device, &uniform_allocation, NULL,
                &state->transform_uniform_memory);
        if (result != VK_SUCCESS) return from_vk(result);
        result = vkBindBufferMemory(state->device, state->transform_uniform_buffer,
                state->transform_uniform_memory, 0);
        if (result != VK_SUCCESS) return from_vk(result);
        result = vkMapMemory(state->device, state->transform_uniform_memory, 0,
                uniform_requirements.size, 0, &state->mapped_transform_uniforms);
        if (result != VK_SUCCESS) return from_vk(result);
        memset(state->mapped_transform_uniforms, 0, AFFINE_UNIFORM_BYTES);

        state->base_reserved_bytes += uniform_requirements.size;
        if (state->resource_registry.set_budget(
                (uint64_t)config.memory_budget_bytes - state->base_reserved_bytes) !=
                Xbox360GpuResourceRegistry::RESULT_OK) return RESULT_OUT_OF_MEMORY;

        VkDescriptorSetLayoutBinding transform_binding;
        memset(&transform_binding, 0, sizeof(transform_binding));
        transform_binding.binding = 0;
        transform_binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        transform_binding.descriptorCount = 1;
        transform_binding.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        VkDescriptorSetLayoutCreateInfo transform_set_layout_info;
        memset(&transform_set_layout_info, 0, sizeof(transform_set_layout_info));
        transform_set_layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        transform_set_layout_info.bindingCount = 1;
        transform_set_layout_info.pBindings = &transform_binding;
        result = vkCreateDescriptorSetLayout(state->device, &transform_set_layout_info,
                NULL, &state->transform_descriptor_set_layout);
        if (result != VK_SUCCESS) return from_vk(result);

        VkPipelineLayoutCreateInfo transform_layout_info;
        memset(&transform_layout_info, 0, sizeof(transform_layout_info));
        transform_layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        transform_layout_info.setLayoutCount = 1;
        transform_layout_info.pSetLayouts = &state->transform_descriptor_set_layout;
        result = vkCreatePipelineLayout(state->device, &transform_layout_info,
                NULL, &state->transform_pipeline_layout);
        if (result != VK_SUCCESS) return from_vk(result);

        VkDescriptorPoolSize transform_pool_size;
        memset(&transform_pool_size, 0, sizeof(transform_pool_size));
        transform_pool_size.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        transform_pool_size.descriptorCount = 1;
        VkDescriptorPoolCreateInfo transform_pool_info;
        memset(&transform_pool_info, 0, sizeof(transform_pool_info));
        transform_pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        transform_pool_info.maxSets = 1;
        transform_pool_info.poolSizeCount = 1;
        transform_pool_info.pPoolSizes = &transform_pool_size;
        result = vkCreateDescriptorPool(state->device, &transform_pool_info, NULL,
                &state->transform_descriptor_pool);
        if (result != VK_SUCCESS) return from_vk(result);

        VkDescriptorSetAllocateInfo transform_set_info;
        memset(&transform_set_info, 0, sizeof(transform_set_info));
        transform_set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        transform_set_info.descriptorPool = state->transform_descriptor_pool;
        transform_set_info.descriptorSetCount = 1;
        transform_set_info.pSetLayouts = &state->transform_descriptor_set_layout;
        result = vkAllocateDescriptorSets(state->device, &transform_set_info,
                &state->transform_descriptor_set);
        if (result != VK_SUCCESS) return from_vk(result);

        VkDescriptorBufferInfo transform_buffer_descriptor;
        memset(&transform_buffer_descriptor, 0, sizeof(transform_buffer_descriptor));
        transform_buffer_descriptor.buffer = state->transform_uniform_buffer;
        transform_buffer_descriptor.offset = 0;
        transform_buffer_descriptor.range = AFFINE_UNIFORM_BYTES;
        VkWriteDescriptorSet transform_write;
        memset(&transform_write, 0, sizeof(transform_write));
        transform_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        transform_write.dstSet = state->transform_descriptor_set;
        transform_write.dstBinding = 0;
        transform_write.descriptorCount = 1;
        transform_write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        transform_write.pBufferInfo = &transform_buffer_descriptor;
        vkUpdateDescriptorSets(state->device, 1, &transform_write, 0, NULL);

        VkShaderModuleCreateInfo transform_shader_info;
        memset(&transform_shader_info, 0, sizeof(transform_shader_info));
        transform_shader_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        transform_shader_info.codeSize = XBOX360_V4X_MATRIX_INDEX_VERT_SPIRV_BYTES;
        transform_shader_info.pCode = xbox360_v4x_matrix_index_vert_spirv;
        result = vkCreateShaderModule(state->device, &transform_shader_info,
                NULL, &state->transform_vertex_shader);
        if (result != VK_SUCCESS) return from_vk(result);

        VkPipelineShaderStageCreateInfo transform_stages[2];
        memset(transform_stages, 0, sizeof(transform_stages));
        transform_stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        transform_stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        transform_stages[0].module = state->transform_vertex_shader;
        transform_stages[0].pName = "main";
        transform_stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        transform_stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        transform_stages[1].module = state->fragment_shader;
        transform_stages[1].pName = "main";

        VkVertexInputBindingDescription transform_vertex_binding;
        transform_vertex_binding.binding = 0;
        transform_vertex_binding.stride = sizeof(TransformVertex);
        transform_vertex_binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
        VkVertexInputAttributeDescription transform_attributes[2];
        memset(transform_attributes, 0, sizeof(transform_attributes));
        transform_attributes[0].location = 0;
        transform_attributes[0].binding = 0;
        transform_attributes[0].format = VK_FORMAT_R32G32B32A32_SFLOAT;
        transform_attributes[0].offset = (uint32_t)offsetof(TransformVertex, position);
        transform_attributes[1].location = 2;
        transform_attributes[1].binding = 0;
        transform_attributes[1].format = VK_FORMAT_R32_SFLOAT;
        transform_attributes[1].offset = (uint32_t)offsetof(TransformVertex, matrix_index);
        VkPipelineVertexInputStateCreateInfo transform_vertex_input;
        memset(&transform_vertex_input, 0, sizeof(transform_vertex_input));
        transform_vertex_input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        transform_vertex_input.vertexBindingDescriptionCount = 1;
        transform_vertex_input.pVertexBindingDescriptions = &transform_vertex_binding;
        transform_vertex_input.vertexAttributeDescriptionCount = 2;
        transform_vertex_input.pVertexAttributeDescriptions = transform_attributes;

        VkGraphicsPipelineCreateInfo transform_pipeline_info = pipeline_info;
        transform_pipeline_info.pStages = transform_stages;
        transform_pipeline_info.pVertexInputState = &transform_vertex_input;
        transform_pipeline_info.layout = state->transform_pipeline_layout;
        result = vkCreateGraphicsPipelines(state->device, VK_NULL_HANDLE, 1,
                &transform_pipeline_info, NULL, &state->transform_pipeline);
        if (result != VK_SUCCESS) return from_vk(result);
        state->transform_pipeline_ready = true;
    }

    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::create_command_resources() {
    VkCommandPoolCreateInfo pool_info;
    memset(&pool_info, 0, sizeof(pool_info));
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_info.queueFamilyIndex = 0;
    VkResult result = vkCreateCommandPool(state->device, &pool_info, NULL, &state->command_pool);
    if (result != VK_SUCCESS) return from_vk(result);

    VkCommandBufferAllocateInfo command_info;
    memset(&command_info, 0, sizeof(command_info));
    command_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    command_info.commandPool = state->command_pool;
    command_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    command_info.commandBufferCount = 1;
    result = vkAllocateCommandBuffers(state->device, &command_info, &state->command_buffer);
    if (result != VK_SUCCESS) return from_vk(result);

    VkSemaphoreCreateInfo semaphore_info;
    memset(&semaphore_info, 0, sizeof(semaphore_info));
    semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    result = vkCreateSemaphore(state->device, &semaphore_info, NULL, &state->image_acquired);
    if (result != VK_SUCCESS) return from_vk(result);
    result = vkCreateSemaphore(state->device, &semaphore_info, NULL, &state->render_complete);
    if (result != VK_SUCCESS) return from_vk(result);

    VkFenceCreateInfo fence_info;
    memset(&fence_info, 0, sizeof(fence_info));
    fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    result = vkCreateFence(state->device, &fence_info, NULL, &state->frame_fence);
    if (result != VK_SUCCESS) return from_vk(result);
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::initialize(const Config &p_config) {
    if (state) return RESULT_INVALID_STATE;
    config = p_config;
    state = new (std::nothrow) State();
    if (!state) return RESULT_OUT_OF_MEMORY;

    Xbox360GpuFramePreflight::Config preflight_config;
    preflight_config.max_vertices = config.max_frame_vertices;
    preflight_config.max_upload_bytes = required_vertex_bytes(config.max_frame_vertices);
    state->frame_preflight = Xbox360GpuFramePreflight(preflight_config);

    Result result = create_instance_and_surface();
    if (result == RESULT_OK) result = query_capabilities();
    if (result == RESULT_OK)
        result = validate_config(config, capabilities,
                FEATURE_OPAQUE_TRIANGLES | FEATURE_DEPTH_TEST);
    if (result == RESULT_OK) result = create_device_and_swapchain();
    if (result == RESULT_OK) result = create_render_resources();
    if (result == RESULT_OK) result = create_command_resources();
    if (result != RESULT_OK) {
        xsdk_log_write("vulkan4xenon adapter: initialization failed (%u)", (unsigned)result);
        shutdown();
        return result;
    }
    state->initialized = true;
    state->vertex_capacity = config.max_frame_vertices;
    xsdk_log_write("vulkan4xenon adapter: initialized %ux%u, %u swapchain images, %u vertices",
            (unsigned)config.width, (unsigned)config.height,
            (unsigned)state->image_count, (unsigned)state->vertex_capacity);
    return RESULT_OK;
}

void Xbox360Vulkan4xenonGpuDevice::get_capabilities(Capabilities &out) const {
    out = capabilities;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::begin_frame() {
    if (!state || !state->initialized || state->frame_open) return RESULT_INVALID_STATE;
    if (state->frame_uses_persistent_vertex_buffer) cancel_frame_resource_pin();
    if (state->frame_uses_index_buffer) cancel_frame_index_pin();
    if (state->frame_uses_texture) cancel_frame_texture_pin();
    state->vertex_count = 0;
    state->persistent_vertex_count = 0;
    state->frame_uses_persistent_vertex_buffer = false;
    state->frame_resource_reference = Xbox360GpuResourceRegistry::Reference();
    state->frame_uses_index_buffer = false;
    state->persistent_index_count = 0;
    state->frame_index_resource_reference = Xbox360GpuResourceRegistry::Reference();
    state->frame_uses_texture = false;
    state->textured_vertex_count = 0;
    state->frame_texture_reference = Xbox360GpuResourceRegistry::Reference();
    state->frame_uses_affine = false;
    state->affine_vertex_count = 0;
    state->clear_set = false;
    state->frame_rejected = false;
    if (state->frame_preflight.begin_frame() != Xbox360GpuFramePreflight::RESULT_OK)
        return RESULT_INVALID_STATE;
    state->frame_open = true;
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::clear(uint32_t argb8) {
    if (!state || !state->frame_open || state->frame_rejected ||
            state->clear_set || state->vertex_count != 0 ||
            state->frame_uses_persistent_vertex_buffer || state->frame_uses_index_buffer ||
            state->frame_uses_texture || state->frame_uses_affine) {
        if (state) state->frame_rejected = true;
        return RESULT_INVALID_STATE;
    }
    if ((argb8 >> 24) != 0xFFu) {
        Xbox360GpuFramePreflight::Operation unsupported;
        unsupported.type = Xbox360GpuFramePreflight::OP_UNKNOWN;
        (void)state->frame_preflight.record(unsupported);
        state->frame_rejected = true;
        return RESULT_UNSUPPORTED;
    }
    Xbox360GpuFramePreflight::Operation operation;
    operation.type = Xbox360GpuFramePreflight::OP_CLEAR;
    if (state->frame_preflight.record(operation) != Xbox360GpuFramePreflight::RESULT_OK) {
        state->frame_rejected = true;
        return RESULT_UNSUPPORTED;
    }
    state->clear_argb = argb8;
    state->clear_set = true;
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::draw_opaque_triangles(
        const Vertex *vertices, uint32_t vertex_count) {
    if (!state || !state->frame_open || !state->clear_set || state->frame_rejected ||
            state->frame_uses_persistent_vertex_buffer || state->frame_uses_index_buffer ||
            state->frame_uses_texture || state->frame_uses_affine) {
        if (state && (state->frame_uses_persistent_vertex_buffer ||
                state->frame_uses_index_buffer || state->frame_uses_texture ||
                state->frame_uses_affine))
            state->frame_rejected = true;
        return RESULT_INVALID_STATE;
    }
    if (!vertices || vertex_count == 0 || (vertex_count % 3u) != 0u) {
        state->frame_rejected = true;
        return RESULT_INVALID_ARGUMENT;
    }
    if (state->vertex_count > state->vertex_capacity ||
            vertex_count > state->vertex_capacity - state->vertex_count) {
        state->frame_rejected = true;
        return RESULT_OUT_OF_MEMORY;
    }
    Xbox360GpuFramePreflight::Operation operation;
    operation.type = Xbox360GpuFramePreflight::OP_OPAQUE_TRIANGLES;
    operation.vertex_count = vertex_count;
    operation.upload_bytes = required_vertex_bytes(vertex_count);
    if (state->frame_preflight.record(operation) != Xbox360GpuFramePreflight::RESULT_OK) {
        state->frame_rejected = true;
        return RESULT_OUT_OF_MEMORY;
    }
    for (uint32_t i = 0; i < vertex_count; ++i) {
        for (int component = 0; component < 4; ++component) {
            if (!finite_float(vertices[i].position[component]) ||
                    !finite_float(vertices[i].color[component])) {
                state->frame_rejected = true;
                return RESULT_INVALID_ARGUMENT;
            }
        }
        if (vertices[i].position[3] <= 0.0f ||
                vertices[i].color[0] < 0.0f || vertices[i].color[0] > 1.0f ||
                vertices[i].color[1] < 0.0f || vertices[i].color[1] > 1.0f ||
                vertices[i].color[2] < 0.0f || vertices[i].color[2] > 1.0f ||
                vertices[i].color[3] < 0.999f || vertices[i].color[3] > 1.001f) {
            state->frame_rejected = true;
            return RESULT_UNSUPPORTED;
        }
    }
    Vertex *destination = (Vertex *)state->mapped_vertices;
    memcpy(destination + state->vertex_count, vertices, (size_t)vertex_count * sizeof(Vertex));
    state->vertex_count += vertex_count;
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::create_vertex_buffer(
        const Vertex *vertices, uint32_t vertex_count, ResourceReference *out_reference) {
    if (!state || !state->initialized || !out_reference) return RESULT_INVALID_STATE;
    *out_reference = ResourceReference();
    if (vertex_count > config.max_frame_vertices ||
            !valid_vertex_payload(vertices, vertex_count)) return RESULT_INVALID_ARGUMENT;
    Xbox360GpuResourceRegistry::Reference current_reference;
    Xbox360GpuResourceRegistry::Result validation =
            state->resource_registry.resolve(to_registry_handle(handle), &current_reference);
    if (validation != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(validation);
    Xbox360GpuResourceRegistry::Info current_info;
    validation = state->resource_registry.inspect(current_reference, &current_info);
    if (validation != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(validation);
    if (current_info.kind != Xbox360GpuResourceRegistry::RESOURCE_VERTEX_BUFFER)
        return RESULT_INVALID_ARGUMENT;

    uint32_t native_index = Xbox360GpuResourceRegistry::MAX_VERSIONS;
    for (uint32_t i = 0; i < Xbox360GpuResourceRegistry::MAX_VERSIONS; ++i) {
        if (!state->persistent_vertex_buffers[i].occupied) {
            native_index = i;
            break;
        }
    }
    if (native_index == Xbox360GpuResourceRegistry::MAX_VERSIONS)
        return RESULT_OUT_OF_MEMORY;

    NativeVertexBufferResource native;
    Result result = allocate_native_vertex_buffer(state->physical_device, state->device,
            vertices, vertex_count, &native);
    if (result != RESULT_OK) return result;

    Xbox360GpuResourceRegistry::Handle handle;
    Xbox360GpuResourceRegistry::Result registry_result =
            state->resource_registry.create(Xbox360GpuResourceRegistry::RESOURCE_VERTEX_BUFFER,
                    native.allocation_size, &handle);
    if (registry_result != Xbox360GpuResourceRegistry::RESULT_OK) {
        destroy_native_vertex_buffer(state->device, &native);
        return from_registry(registry_result);
    }
    Xbox360GpuResourceRegistry::Reference reference;
    registry_result = state->resource_registry.resolve(handle, &reference);
    if (registry_result != Xbox360GpuResourceRegistry::RESULT_OK) {
        (void)state->resource_registry.destroy(handle);
        state->completed_fence_value = state->submitted_fence_value;
        collect_retired_resources();
        destroy_native_vertex_buffer(state->device, &native);
        return from_registry(registry_result);
    }
    native.reference = reference;
    state->persistent_vertex_buffers[native_index] = native;
    *out_reference = from_registry_reference(reference);
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::update_vertex_buffer(
        const ResourceHandle &handle, const Vertex *vertices, uint32_t vertex_count,
        ResourceReference *out_reference) {
    if (!state || !state->initialized || !out_reference || !handle.is_valid())
        return RESULT_INVALID_ARGUMENT;
    *out_reference = ResourceReference();
    if (vertex_count > config.max_frame_vertices ||
            !valid_vertex_payload(vertices, vertex_count)) return RESULT_INVALID_ARGUMENT;
    Xbox360GpuResourceRegistry::Reference current_reference;
    Xbox360GpuResourceRegistry::Result validation =
            state->resource_registry.resolve(to_registry_handle(handle), &current_reference);
    if (validation != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(validation);
    Xbox360GpuResourceRegistry::Info current_info;
    validation = state->resource_registry.inspect(current_reference, &current_info);
    if (validation != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(validation);
    if (current_info.kind != Xbox360GpuResourceRegistry::RESOURCE_VERTEX_BUFFER)
        return RESULT_INVALID_ARGUMENT;

    uint32_t native_index = Xbox360GpuResourceRegistry::MAX_VERSIONS;
    for (uint32_t i = 0; i < Xbox360GpuResourceRegistry::MAX_VERSIONS; ++i) {
        if (!state->persistent_vertex_buffers[i].occupied) {
            native_index = i;
            break;
        }
    }
    if (native_index == Xbox360GpuResourceRegistry::MAX_VERSIONS)
        return RESULT_OUT_OF_MEMORY;

    NativeVertexBufferResource native;
    Result result = allocate_native_vertex_buffer(state->physical_device, state->device,
            vertices, vertex_count, &native);
    if (result != RESULT_OK) return result;

    Xbox360GpuResourceRegistry::Reference next_reference;
    const Xbox360GpuResourceRegistry::Result registry_result =
            state->resource_registry.update(to_registry_handle(handle),
                    native.allocation_size, &next_reference);
    if (registry_result != Xbox360GpuResourceRegistry::RESULT_OK) {
        destroy_native_vertex_buffer(state->device, &native);
        return from_registry(registry_result);
    }
    native.reference = next_reference;
    state->persistent_vertex_buffers[native_index] = native;
    *out_reference = from_registry_reference(next_reference);
    collect_retired_resources();
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::destroy_vertex_buffer(
        const ResourceHandle &handle) {
    if (!state || !state->initialized || !handle.is_valid()) return RESULT_INVALID_ARGUMENT;
    Xbox360GpuResourceRegistry::Reference current_reference;
    Xbox360GpuResourceRegistry::Result result =
            state->resource_registry.resolve(to_registry_handle(handle), &current_reference);
    if (result != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(result);
    Xbox360GpuResourceRegistry::Info current_info;
    result = state->resource_registry.inspect(current_reference, &current_info);
    if (result != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(result);
    if (current_info.kind != Xbox360GpuResourceRegistry::RESOURCE_VERTEX_BUFFER)
        return RESULT_INVALID_ARGUMENT;
    result = state->resource_registry.destroy(to_registry_handle(handle));
    if (result != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(result);
    collect_retired_resources();
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::draw_opaque_vertex_buffer(
        const ResourceReference &reference, uint32_t vertex_count) {
    if (!state || !state->initialized || !state->frame_open ||
            !state->clear_set || state->frame_rejected ||
            state->vertex_count != 0 || state->frame_uses_persistent_vertex_buffer ||
            state->frame_uses_index_buffer || state->frame_uses_texture ||
            state->frame_uses_affine) {
        if (state) state->frame_rejected = true;
        return RESULT_INVALID_STATE;
    }
    if (vertex_count == 0 || (vertex_count % 3u) != 0u || !reference.is_valid()) {
        state->frame_rejected = true;
        return RESULT_INVALID_ARGUMENT;
    }
    const int native_index = find_native_vertex_buffer(reference);
    if (native_index < 0 ||
            vertex_count > state->persistent_vertex_buffers[(uint32_t)native_index].vertex_count) {
        state->frame_rejected = true;
        return RESULT_INVALID_ARGUMENT;
    }

    Xbox360GpuFramePreflight::Operation operation;
    operation.type = Xbox360GpuFramePreflight::OP_PERSISTENT_VERTEX_BUFFER;
    operation.vertex_count = vertex_count;
    if (state->frame_preflight.record(operation) != Xbox360GpuFramePreflight::RESULT_OK) {
        state->frame_rejected = true;
        return RESULT_OUT_OF_MEMORY;
    }
    const Xbox360GpuResourceRegistry::Result result =
            state->resource_registry.pin(to_registry_reference(reference));
    if (result != Xbox360GpuResourceRegistry::RESULT_OK) {
        state->frame_rejected = true;
        return from_registry(result);
    }
    state->frame_uses_persistent_vertex_buffer = true;
    state->persistent_vertex_count = vertex_count;
    state->frame_resource_reference = to_registry_reference(reference);
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::create_index_buffer(
        const uint32_t *indices, uint32_t index_count, ResourceReference *out_reference) {
    if (!state || !state->initialized || !out_reference) return RESULT_INVALID_STATE;
    *out_reference = ResourceReference();
    if (!valid_index_payload(indices, index_count, config.max_frame_vertices))
        return RESULT_INVALID_ARGUMENT;
    Xbox360GpuResourceRegistry::Reference current_reference;
    Xbox360GpuResourceRegistry::Result validation =
            state->resource_registry.resolve(to_registry_handle(handle), &current_reference);
    if (validation != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(validation);
    Xbox360GpuResourceRegistry::Info current_info;
    validation = state->resource_registry.inspect(current_reference, &current_info);
    if (validation != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(validation);
    if (current_info.kind != Xbox360GpuResourceRegistry::RESOURCE_INDEX_BUFFER)
        return RESULT_INVALID_ARGUMENT;

    uint32_t native_index = Xbox360GpuResourceRegistry::MAX_VERSIONS;
    for (uint32_t i = 0; i < Xbox360GpuResourceRegistry::MAX_VERSIONS; ++i) {
        if (!state->persistent_index_buffers[i].occupied) {
            native_index = i;
            break;
        }
    }
    if (native_index == Xbox360GpuResourceRegistry::MAX_VERSIONS)
        return RESULT_OUT_OF_MEMORY;

    NativeIndexBufferResource native;
    Result result = allocate_native_index_buffer(state->physical_device, state->device,
            indices, index_count, config.max_frame_vertices, &native);
    if (result != RESULT_OK) return result;

    Xbox360GpuResourceRegistry::Handle handle;
    Xbox360GpuResourceRegistry::Result registry_result =
            state->resource_registry.create(Xbox360GpuResourceRegistry::RESOURCE_INDEX_BUFFER,
                    native.allocation_size, &handle);
    if (registry_result != Xbox360GpuResourceRegistry::RESULT_OK) {
        destroy_native_index_buffer(state->device, &native);
        return from_registry(registry_result);
    }
    Xbox360GpuResourceRegistry::Reference reference;
    registry_result = state->resource_registry.resolve(handle, &reference);
    if (registry_result != Xbox360GpuResourceRegistry::RESULT_OK) {
        (void)state->resource_registry.destroy(handle);
        state->completed_fence_value = state->submitted_fence_value;
        collect_retired_resources();
        destroy_native_index_buffer(state->device, &native);
        return from_registry(registry_result);
    }
    native.reference = reference;
    state->persistent_index_buffers[native_index] = native;
    *out_reference = from_registry_reference(reference);
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::update_index_buffer(
        const ResourceHandle &handle, const uint32_t *indices, uint32_t index_count,
        ResourceReference *out_reference) {
    if (!state || !state->initialized || !out_reference || !handle.is_valid())
        return RESULT_INVALID_ARGUMENT;
    *out_reference = ResourceReference();
    if (!valid_index_payload(indices, index_count, config.max_frame_vertices))
        return RESULT_INVALID_ARGUMENT;
    Xbox360GpuResourceRegistry::Reference current_reference;
    Xbox360GpuResourceRegistry::Result validation =
            state->resource_registry.resolve(to_registry_handle(handle), &current_reference);
    if (validation != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(validation);
    Xbox360GpuResourceRegistry::Info current_info;
    validation = state->resource_registry.inspect(current_reference, &current_info);
    if (validation != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(validation);
    if (current_info.kind != Xbox360GpuResourceRegistry::RESOURCE_INDEX_BUFFER)
        return RESULT_INVALID_ARGUMENT;

    uint32_t native_index = Xbox360GpuResourceRegistry::MAX_VERSIONS;
    for (uint32_t i = 0; i < Xbox360GpuResourceRegistry::MAX_VERSIONS; ++i) {
        if (!state->persistent_index_buffers[i].occupied) {
            native_index = i;
            break;
        }
    }
    if (native_index == Xbox360GpuResourceRegistry::MAX_VERSIONS)
        return RESULT_OUT_OF_MEMORY;

    NativeIndexBufferResource native;
    Result result = allocate_native_index_buffer(state->physical_device, state->device,
            indices, index_count, config.max_frame_vertices, &native);
    if (result != RESULT_OK) return result;

    Xbox360GpuResourceRegistry::Reference next_reference;
    const Xbox360GpuResourceRegistry::Result registry_result =
            state->resource_registry.update(to_registry_handle(handle),
                    native.allocation_size, &next_reference);
    if (registry_result != Xbox360GpuResourceRegistry::RESULT_OK) {
        destroy_native_index_buffer(state->device, &native);
        return from_registry(registry_result);
    }
    native.reference = next_reference;
    state->persistent_index_buffers[native_index] = native;
    *out_reference = from_registry_reference(next_reference);
    collect_retired_resources();
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::destroy_index_buffer(
        const ResourceHandle &handle) {
    if (!state || !state->initialized || !handle.is_valid()) return RESULT_INVALID_ARGUMENT;
    Xbox360GpuResourceRegistry::Reference current_reference;
    Xbox360GpuResourceRegistry::Result result =
            state->resource_registry.resolve(to_registry_handle(handle), &current_reference);
    if (result != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(result);
    Xbox360GpuResourceRegistry::Info current_info;
    result = state->resource_registry.inspect(current_reference, &current_info);
    if (result != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(result);
    if (current_info.kind != Xbox360GpuResourceRegistry::RESOURCE_INDEX_BUFFER)
        return RESULT_INVALID_ARGUMENT;
    result = state->resource_registry.destroy(to_registry_handle(handle));
    if (result != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(result);
    collect_retired_resources();
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::draw_opaque_indexed_triangles(
        const ResourceReference &vertex_reference, const ResourceReference &index_reference,
        uint32_t index_count) {
    if (!state || !state->initialized || !state->frame_open || !state->clear_set ||
            state->frame_rejected || state->vertex_count != 0 ||
            state->frame_uses_persistent_vertex_buffer || state->frame_uses_index_buffer ||
            state->frame_uses_texture || state->frame_uses_affine) {
        if (state) state->frame_rejected = true;
        return RESULT_INVALID_STATE;
    }
    if (index_count == 0 || index_count % 3u != 0u ||
            !vertex_reference.is_valid() || !index_reference.is_valid()) {
        state->frame_rejected = true;
        return RESULT_INVALID_ARGUMENT;
    }
    const int vertex_native_index = find_native_vertex_buffer(vertex_reference);
    const int index_native_index = find_native_index_buffer(index_reference);
    if (vertex_native_index < 0 || index_native_index < 0) {
        state->frame_rejected = true;
        return RESULT_INVALID_ARGUMENT;
    }
    NativeVertexBufferResource &vertex_native =
            state->persistent_vertex_buffers[(uint32_t)vertex_native_index];
    NativeIndexBufferResource &index_native =
            state->persistent_index_buffers[(uint32_t)index_native_index];
    if (index_count > index_native.index_count) {
        state->frame_rejected = true;
        return RESULT_INVALID_ARGUMENT;
    }
    const uint32_t *indices = (const uint32_t *)index_native.mapped;
    for (uint32_t i = 0; i < index_count; ++i) {
        if (indices[i] >= vertex_native.vertex_count) {
            state->frame_rejected = true;
            return RESULT_INVALID_ARGUMENT;
        }
    }

    Xbox360GpuFramePreflight::Operation operation;
    operation.type = Xbox360GpuFramePreflight::OP_PERSISTENT_INDEXED_TRIANGLES;
    operation.vertex_count = index_count;
    if (state->frame_preflight.record(operation) != Xbox360GpuFramePreflight::RESULT_OK) {
        state->frame_rejected = true;
        return RESULT_OUT_OF_MEMORY;
    }

    const Xbox360GpuResourceRegistry::Result vertex_pin =
            state->resource_registry.pin(to_registry_reference(vertex_reference));
    if (vertex_pin != Xbox360GpuResourceRegistry::RESULT_OK) {
        state->frame_rejected = true;
        return from_registry(vertex_pin);
    }
    const Xbox360GpuResourceRegistry::Result index_pin =
            state->resource_registry.pin(to_registry_reference(index_reference));
    if (index_pin != Xbox360GpuResourceRegistry::RESULT_OK) {
        (void)state->resource_registry.cancel_recording(to_registry_reference(vertex_reference));
        state->frame_rejected = true;
        return from_registry(index_pin);
    }

    state->frame_uses_persistent_vertex_buffer = true;
    state->persistent_vertex_count = vertex_native.vertex_count;
    state->frame_resource_reference = to_registry_reference(vertex_reference);
    state->frame_uses_index_buffer = true;
    state->persistent_index_count = index_count;
    state->frame_index_resource_reference = to_registry_reference(index_reference);
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::create_texture_rgba8(
        uint32_t width, uint32_t height, const uint8_t *rgba_pixels,
        uint32_t row_stride, bool linear_filter, ResourceReference *out_reference) {
    if (!state || !state->initialized || !out_reference)
        return RESULT_INVALID_STATE;
    if ((capabilities.feature_mask & FEATURE_TEXTURED_TRIANGLES) == 0)
        return RESULT_UNSUPPORTED;
    *out_reference = ResourceReference();
    if (!rgba_pixels || width == 0 || height == 0 || width > UINT32_MAX / 4u ||
            row_stride < width * 4u) return RESULT_INVALID_ARGUMENT;

    uint32_t native_index = Xbox360GpuResourceRegistry::MAX_VERSIONS;
    for (uint32_t i = 0; i < Xbox360GpuResourceRegistry::MAX_VERSIONS; ++i) {
        if (!state->persistent_textures[i].occupied) {
            native_index = i;
            break;
        }
    }
    if (native_index == Xbox360GpuResourceRegistry::MAX_VERSIONS)
        return RESULT_OUT_OF_MEMORY;

    NativeTextureResource native;
    Result result = allocate_native_texture_rgba8(state->physical_device, state->device,
            state->queue, state->command_pool, state->texture_descriptor_set_layout,
            width, height, rgba_pixels, row_stride, linear_filter, &native);
    if (result != RESULT_OK) {
        if (result == RESULT_DEVICE_LOST) state->initialized = false;
        return result;
    }

    Xbox360GpuResourceRegistry::Handle handle;
    const Xbox360GpuResourceRegistry::Result registry_result =
            state->resource_registry.create(Xbox360GpuResourceRegistry::RESOURCE_TEXTURE,
                    native.allocation_size, &handle);
    if (registry_result != Xbox360GpuResourceRegistry::RESULT_OK) {
        destroy_native_texture(state->device, &native);
        return from_registry(registry_result);
    }
    Xbox360GpuResourceRegistry::Reference reference;
    const Xbox360GpuResourceRegistry::Result resolve_result =
            state->resource_registry.resolve(handle, &reference);
    if (resolve_result != Xbox360GpuResourceRegistry::RESULT_OK) {
        (void)state->resource_registry.destroy(handle);
        state->completed_fence_value = state->submitted_fence_value;
        collect_retired_resources();
        destroy_native_texture(state->device, &native);
        return from_registry(resolve_result);
    }
    native.reference = reference;
    state->persistent_textures[native_index] = native;
    *out_reference = from_registry_reference(reference);
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::update_texture_rgba8(
        const ResourceHandle &handle, uint32_t width, uint32_t height,
        const uint8_t *rgba_pixels, uint32_t row_stride, bool linear_filter,
        ResourceReference *out_reference) {
    if (!state || !state->initialized || !out_reference || !handle.is_valid())
        return RESULT_INVALID_ARGUMENT;
    if ((capabilities.feature_mask & FEATURE_TEXTURED_TRIANGLES) == 0)
        return RESULT_UNSUPPORTED;
    *out_reference = ResourceReference();
    if (!rgba_pixels || width == 0 || height == 0 || width > UINT32_MAX / 4u ||
            row_stride < width * 4u) return RESULT_INVALID_ARGUMENT;

    Xbox360GpuResourceRegistry::Reference current_reference;
    Xbox360GpuResourceRegistry::Result validation =
            state->resource_registry.resolve(to_registry_handle(handle), &current_reference);
    if (validation != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(validation);
    Xbox360GpuResourceRegistry::Info current_info;
    validation = state->resource_registry.inspect(current_reference, &current_info);
    if (validation != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(validation);
    if (current_info.kind != Xbox360GpuResourceRegistry::RESOURCE_TEXTURE)
        return RESULT_INVALID_ARGUMENT;

    uint32_t native_index = Xbox360GpuResourceRegistry::MAX_VERSIONS;
    for (uint32_t i = 0; i < Xbox360GpuResourceRegistry::MAX_VERSIONS; ++i) {
        if (!state->persistent_textures[i].occupied) {
            native_index = i;
            break;
        }
    }
    if (native_index == Xbox360GpuResourceRegistry::MAX_VERSIONS)
        return RESULT_OUT_OF_MEMORY;

    NativeTextureResource native;
    Result result = allocate_native_texture_rgba8(state->physical_device, state->device,
            state->queue, state->command_pool, state->texture_descriptor_set_layout,
            width, height, rgba_pixels, row_stride, linear_filter, &native);
    if (result != RESULT_OK) return result;

    Xbox360GpuResourceRegistry::Reference next_reference;
    const Xbox360GpuResourceRegistry::Result registry_result =
            state->resource_registry.update(to_registry_handle(handle),
                    native.allocation_size, &next_reference);
    if (registry_result != Xbox360GpuResourceRegistry::RESULT_OK) {
        destroy_native_texture(state->device, &native);
        return from_registry(registry_result);
    }
    native.reference = next_reference;
    state->persistent_textures[native_index] = native;
    *out_reference = from_registry_reference(next_reference);
    collect_retired_resources();
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::destroy_texture(
        const ResourceHandle &handle) {
    if (!state || !state->initialized || !handle.is_valid())
        return RESULT_INVALID_ARGUMENT;
    Xbox360GpuResourceRegistry::Reference current_reference;
    Xbox360GpuResourceRegistry::Result result =
            state->resource_registry.resolve(to_registry_handle(handle), &current_reference);
    if (result != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(result);
    Xbox360GpuResourceRegistry::Info current_info;
    result = state->resource_registry.inspect(current_reference, &current_info);
    if (result != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(result);
    if (current_info.kind != Xbox360GpuResourceRegistry::RESOURCE_TEXTURE)
        return RESULT_INVALID_ARGUMENT;
    result = state->resource_registry.destroy(to_registry_handle(handle));
    if (result != Xbox360GpuResourceRegistry::RESULT_OK) return from_registry(result);
    collect_retired_resources();
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::draw_opaque_textured_triangles(
        const TextureVertex *vertices, uint32_t vertex_count,
        const ResourceReference &texture_reference) {
    if (!state || !state->initialized || !state->frame_open || !state->clear_set ||
            (capabilities.feature_mask & FEATURE_TEXTURED_TRIANGLES) == 0 ||
            state->frame_rejected || state->vertex_count != 0 ||
            state->frame_uses_persistent_vertex_buffer || state->frame_uses_index_buffer ||
            state->frame_uses_texture || state->frame_uses_affine) {
        if (state) state->frame_rejected = true;
        return RESULT_INVALID_STATE;
    }
    if (!vertices || vertex_count == 0 || vertex_count % 3u != 0u ||
            vertex_count > state->vertex_capacity || !texture_reference.is_valid()) {
        state->frame_rejected = true;
        return RESULT_INVALID_ARGUMENT;
    }
    for (uint32_t i = 0; i < vertex_count; ++i) {
        if (!finite_float(vertices[i].position[0]) ||
                !finite_float(vertices[i].position[1]) ||
                !finite_float(vertices[i].position[2]) ||
                !finite_float(vertices[i].position[3]) ||
                !finite_float(vertices[i].uv[0]) || !finite_float(vertices[i].uv[1]) ||
                vertices[i].position[3] <= 0.0f ||
                vertices[i].uv[0] < 0.0f || vertices[i].uv[0] > 1.0f ||
                vertices[i].uv[1] < 0.0f || vertices[i].uv[1] > 1.0f) {
            state->frame_rejected = true;
            return RESULT_INVALID_ARGUMENT;
        }
    }
    const int native_index = find_native_texture(texture_reference);
    if (native_index < 0) {
        state->frame_rejected = true;
        return RESULT_INVALID_ARGUMENT;
    }

    Xbox360GpuFramePreflight::Operation operation;
    operation.type = Xbox360GpuFramePreflight::OP_TEXTURED_TRIANGLES;
    operation.vertex_count = vertex_count;
    operation.upload_bytes = (uint64_t)vertex_count * sizeof(TextureVertex);
    if (state->frame_preflight.record(operation) != Xbox360GpuFramePreflight::RESULT_OK) {
        state->frame_rejected = true;
        return RESULT_OUT_OF_MEMORY;
    }
    const Xbox360GpuResourceRegistry::Result pin_result =
            state->resource_registry.pin(to_registry_reference(texture_reference));
    if (pin_result != Xbox360GpuResourceRegistry::RESULT_OK) {
        state->frame_rejected = true;
        return from_registry(pin_result);
    }
    memcpy(state->mapped_vertices, vertices,
            (size_t)vertex_count * sizeof(TextureVertex));
    state->frame_uses_texture = true;
    state->textured_vertex_count = vertex_count;
    state->frame_texture_reference = to_registry_reference(texture_reference);
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::draw_affine_opaque_triangles(
        const TransformVertex *vertices, uint32_t vertex_count,
        const float transform_rows[12], const float color_rgba[4]) {
    if (!state || !state->initialized || !state->frame_open || !state->clear_set)
        return RESULT_INVALID_STATE;
    if ((capabilities.feature_mask & FEATURE_AFFINE_TRANSFORMS) == 0 ||
            !state->transform_pipeline_ready || !state->mapped_transform_uniforms)
        return RESULT_UNSUPPORTED;
    if (state->frame_rejected || state->vertex_count != 0 ||
            state->frame_uses_persistent_vertex_buffer || state->frame_uses_index_buffer ||
            state->frame_uses_texture || state->frame_uses_affine) {
        state->frame_rejected = true;
        return RESULT_INVALID_STATE;
    }
    if (!vertices || !transform_rows || !color_rgba || vertex_count == 0 ||
            vertex_count % 3u != 0u || vertex_count > state->vertex_capacity)
        return RESULT_INVALID_ARGUMENT;

    for (uint32_t i = 0; i < 12; ++i) {
        if (!finite_float(transform_rows[i])) return RESULT_INVALID_ARGUMENT;
    }
    if (!finite_float(color_rgba[0]) || !finite_float(color_rgba[1]) ||
            !finite_float(color_rgba[2]) || !finite_float(color_rgba[3]) ||
            color_rgba[0] < 0.0f || color_rgba[0] > 1.0f ||
            color_rgba[1] < 0.0f || color_rgba[1] > 1.0f ||
            color_rgba[2] < 0.0f || color_rgba[2] > 1.0f ||
            color_rgba[3] < 0.999f || color_rgba[3] > 1.001f)
        return RESULT_UNSUPPORTED;

    for (uint32_t i = 0; i < vertex_count; ++i) {
        for (int component = 0; component < 4; ++component) {
            if (!finite_float(vertices[i].position[component]))
                return RESULT_INVALID_ARGUMENT;
        }
        if (!finite_float(vertices[i].matrix_index) ||
                vertices[i].matrix_index != 0.0f ||
                vertices[i].position[3] < 0.999f ||
                vertices[i].position[3] > 1.001f)
            return RESULT_UNSUPPORTED;
    }

    Xbox360GpuFramePreflight::Operation operation;
    operation.type = Xbox360GpuFramePreflight::OP_AFFINE_TRIANGLES;
    operation.vertex_count = vertex_count;
    operation.upload_bytes = (uint64_t)vertex_count * sizeof(TransformVertex);
    if (state->frame_preflight.record(operation) != Xbox360GpuFramePreflight::RESULT_OK) {
        state->frame_rejected = true;
        return RESULT_OUT_OF_MEMORY;
    }

    memcpy(state->mapped_vertices, vertices,
            (size_t)vertex_count * sizeof(TransformVertex));
    memset(state->mapped_transform_uniforms, 0, 256);
    /* UBO layout at the pinned matrix-index shader: 12 vec4 rows
     * (192 bytes, capacity for four 3x4 matrices), followed by four vec4
     * colours (64 bytes). This first-slice API writes matrix 0's first three
     * vec4 rows; matrix_index is validated as zero below. */
    memcpy(state->mapped_transform_uniforms, transform_rows, 12u * sizeof(float));
    memcpy((uint8_t *)state->mapped_transform_uniforms + 192u,
            color_rgba, 4u * sizeof(float));

    state->frame_uses_affine = true;
    state->affine_vertex_count = vertex_count;
    return RESULT_OK;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::submit_and_present() {
    if (!state) return RESULT_INVALID_STATE;
    if (!state->initialized || !state->frame_open ||
            !state->clear_set || state->frame_rejected) {
        cancel_frame_resource_pin();
        cancel_frame_index_pin();
        cancel_frame_texture_pin();
        fail_frame_preflight(state->frame_preflight);
        return RESULT_INVALID_STATE;
    }

    if (state->frame_preflight.finish_preflight() !=
            Xbox360GpuFramePreflight::RESULT_OK) {
        state->frame_rejected = true;
        cancel_frame_resource_pin();
        cancel_frame_index_pin();
        cancel_frame_texture_pin();
        return RESULT_UNSUPPORTED;
    }

    VkBuffer frame_vertex_buffer = state->vertex_buffer;
    VkBuffer frame_index_buffer = VK_NULL_HANDLE;
    VkDescriptorSet frame_texture_descriptor = VK_NULL_HANDLE;
    uint32_t frame_vertex_count = state->vertex_count;
    uint32_t frame_index_count = 0;
    bool textured_frame = false;
    bool affine_frame = false;

    if (state->frame_uses_persistent_vertex_buffer) {
        const int native_index = find_native_vertex_buffer(
                from_registry_reference(state->frame_resource_reference));
        if (native_index < 0) {
            state->frame_rejected = true;
            cancel_frame_resource_pin();
            cancel_frame_index_pin();
            cancel_frame_texture_pin();
            fail_frame_preflight(state->frame_preflight);
            return RESULT_INVALID_STATE;
        }
        frame_vertex_buffer =
                state->persistent_vertex_buffers[(uint32_t)native_index].buffer;
        frame_vertex_count = state->persistent_vertex_count;
    }

    if (state->frame_uses_index_buffer) {
        const int native_index = find_native_index_buffer(
                from_registry_reference(state->frame_index_resource_reference));
        if (native_index < 0) {
            state->frame_rejected = true;
            cancel_frame_resource_pin();
            cancel_frame_index_pin();
            cancel_frame_texture_pin();
            fail_frame_preflight(state->frame_preflight);
            return RESULT_INVALID_STATE;
        }
        frame_index_buffer =
                state->persistent_index_buffers[(uint32_t)native_index].buffer;
        frame_index_count = state->persistent_index_count;
    }

    if (state->frame_uses_texture) {
        const int native_index = find_native_texture(
                from_registry_reference(state->frame_texture_reference));
        if (native_index < 0) {
            state->frame_rejected = true;
            cancel_frame_resource_pin();
            cancel_frame_index_pin();
            cancel_frame_texture_pin();
            fail_frame_preflight(state->frame_preflight);
            return RESULT_INVALID_STATE;
        }
        frame_texture_descriptor =
                state->persistent_textures[(uint32_t)native_index].descriptor_set;
        frame_vertex_buffer = state->vertex_buffer;
        frame_vertex_count = state->textured_vertex_count;
        textured_frame = true;
    }

    if (state->frame_uses_affine) {
        if (!state->transform_pipeline_ready ||
                state->transform_descriptor_set == VK_NULL_HANDLE) {
            state->frame_rejected = true;
            fail_frame_preflight(state->frame_preflight);
            return RESULT_INVALID_STATE;
        }
        frame_vertex_buffer = state->vertex_buffer;
        frame_vertex_count = state->affine_vertex_count;
        affine_frame = true;
    }

    /* This adapter deliberately runs one frame at a time. Any failure while
     * waiting/acquiring/recording disables reuse of its command and semaphore
     * objects; the caller must keep the CPU result as the complete fallback. */
    VkResult result = vkWaitForFences(
            state->device, 1, &state->frame_fence, VK_TRUE, 10000000000ull);
    if (result != VK_SUCCESS) {
        cancel_frame_resource_pin();
        cancel_frame_index_pin();
        cancel_frame_texture_pin();
        fail_frame_preflight(state->frame_preflight);
        state->initialized = false;
        state->frame_open = false;
        return from_vk(result);
    }

    result = vkAcquireNextImageKHR(state->device, state->swapchain,
            10000000000ull, state->image_acquired, VK_NULL_HANDLE, &state->image_index);
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        cancel_frame_resource_pin();
        cancel_frame_index_pin();
        cancel_frame_texture_pin();
        fail_frame_preflight(state->frame_preflight);
        state->initialized = false;
        state->frame_open = false;
        return from_vk(result);
    }

    result = vkResetCommandBuffer(state->command_buffer, 0);
    if (result != VK_SUCCESS) {
        cancel_frame_resource_pin();
        cancel_frame_index_pin();
        cancel_frame_texture_pin();
        fail_frame_preflight(state->frame_preflight);
        state->initialized = false;
        state->frame_open = false;
        return from_vk(result);
    }

    VkCommandBufferBeginInfo begin_info;
    memset(&begin_info, 0, sizeof(begin_info));
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    result = vkBeginCommandBuffer(state->command_buffer, &begin_info);
    if (result != VK_SUCCESS) {
        cancel_frame_resource_pin();
        cancel_frame_index_pin();
        cancel_frame_texture_pin();
        fail_frame_preflight(state->frame_preflight);
        state->initialized = false;
        state->frame_open = false;
        return from_vk(result);
    }

    VkClearValue clears[2];
    memset(clears, 0, sizeof(clears));
    clears[0].color.float32[0] = (float)((state->clear_argb >> 16) & 255u) / 255.0f;
    clears[0].color.float32[1] = (float)((state->clear_argb >> 8) & 255u) / 255.0f;
    clears[0].color.float32[2] = (float)(state->clear_argb & 255u) / 255.0f;
    clears[0].color.float32[3] = (float)((state->clear_argb >> 24) & 255u) / 255.0f;
    clears[1].depthStencil.depth = 1.0f;
    clears[1].depthStencil.stencil = 0;

    VkRenderPassBeginInfo pass;
    memset(&pass, 0, sizeof(pass));
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    pass.renderPass = state->render_pass;
    pass.framebuffer = state->framebuffers[state->image_index];
    pass.renderArea.offset.x = 0;
    pass.renderArea.offset.y = 0;
    pass.renderArea.extent.width = config.width;
    pass.renderArea.extent.height = config.height;
    pass.clearValueCount = 2;
    pass.pClearValues = clears;
    vkCmdBeginRenderPass(state->command_buffer, &pass, VK_SUBPASS_CONTENTS_INLINE);

    if (frame_vertex_count > 0) {
        const VkDeviceSize offset = 0;
        const VkPipeline selected_pipeline = textured_frame ? state->texture_pipeline :
                (affine_frame ? state->transform_pipeline : state->pipeline);
        vkCmdBindPipeline(state->command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                selected_pipeline);
        vkCmdBindVertexBuffers(state->command_buffer, 0, 1, &frame_vertex_buffer, &offset);

        if (textured_frame) {
            vkCmdBindDescriptorSets(state->command_buffer,
                    VK_PIPELINE_BIND_POINT_GRAPHICS, state->texture_pipeline_layout,
                    0, 1, &frame_texture_descriptor, 0, NULL);
            vkCmdDraw(state->command_buffer, frame_vertex_count, 1, 0, 0);
        } else if (affine_frame) {
            vkCmdBindDescriptorSets(state->command_buffer,
                    VK_PIPELINE_BIND_POINT_GRAPHICS, state->transform_pipeline_layout,
                    0, 1, &state->transform_descriptor_set, 0, NULL);
            vkCmdDraw(state->command_buffer, frame_vertex_count, 1, 0, 0);
        } else if (frame_index_count > 0) {
            vkCmdBindIndexBuffer(state->command_buffer, frame_index_buffer,
                    0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(state->command_buffer, frame_index_count, 1, 0, 0, 0);
        } else {
            vkCmdDraw(state->command_buffer, frame_vertex_count, 1, 0, 0);
        }
    }

    vkCmdEndRenderPass(state->command_buffer);
    result = vkEndCommandBuffer(state->command_buffer);
    if (result != VK_SUCCESS) {
        cancel_frame_resource_pin();
        cancel_frame_index_pin();
        cancel_frame_texture_pin();
        fail_frame_preflight(state->frame_preflight);
        state->initialized = false;
        state->frame_open = false;
        return from_vk(result);
    }

    result = vkResetFences(state->device, 1, &state->frame_fence);
    if (result != VK_SUCCESS) {
        cancel_frame_resource_pin();
        cancel_frame_index_pin();
        cancel_frame_texture_pin();
        fail_frame_preflight(state->frame_preflight);
        state->initialized = false;
        state->frame_open = false;
        return from_vk(result);
    }

    const bool uses_retained_resources =
            state->frame_uses_persistent_vertex_buffer || state->frame_uses_texture;
    uint64_t resource_fence_value = 0;
    if (uses_retained_resources) {
        if (state->submitted_fence_value == UINT64_MAX) {
            cancel_frame_resource_pin();
            cancel_frame_index_pin();
            cancel_frame_texture_pin();
            fail_frame_preflight(state->frame_preflight);
            state->initialized = false;
            state->frame_open = false;
            return RESULT_INVALID_STATE;
        }
        resource_fence_value = state->submitted_fence_value + 1u;

        if (state->frame_uses_persistent_vertex_buffer) {
            const Xbox360GpuResourceRegistry::Result pin_result =
                    state->resource_registry.mark_submitted(
                            state->frame_resource_reference, resource_fence_value);
            if (pin_result != Xbox360GpuResourceRegistry::RESULT_OK) {
                state->completed_fence_value = resource_fence_value;
                cancel_frame_resource_pin();
                cancel_frame_index_pin();
                cancel_frame_texture_pin();
                collect_retired_resources();
                fail_frame_preflight(state->frame_preflight);
                state->initialized = false;
                state->frame_open = false;
                return from_registry(pin_result);
            }
        }

        if (state->frame_uses_index_buffer) {
            const Xbox360GpuResourceRegistry::Result pin_result =
                    state->resource_registry.mark_submitted(
                            state->frame_index_resource_reference, resource_fence_value);
            if (pin_result != Xbox360GpuResourceRegistry::RESULT_OK) {
                state->completed_fence_value = resource_fence_value;
                cancel_frame_resource_pin();
                cancel_frame_index_pin();
                cancel_frame_texture_pin();
                collect_retired_resources();
                fail_frame_preflight(state->frame_preflight);
                state->initialized = false;
                state->frame_open = false;
                return from_registry(pin_result);
            }
        }

        if (state->frame_uses_texture) {
            const Xbox360GpuResourceRegistry::Result pin_result =
                    state->resource_registry.mark_submitted(
                            state->frame_texture_reference, resource_fence_value);
            if (pin_result != Xbox360GpuResourceRegistry::RESULT_OK) {
                state->completed_fence_value = resource_fence_value;
                cancel_frame_resource_pin();
                cancel_frame_index_pin();
                cancel_frame_texture_pin();
                collect_retired_resources();
                fail_frame_preflight(state->frame_preflight);
                state->initialized = false;
                state->frame_open = false;
                return from_registry(pin_result);
            }
        }
    }

    const VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit;
    memset(&submit, 0, sizeof(submit));
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &state->image_acquired;
    submit.pWaitDstStageMask = &wait_stage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &state->command_buffer;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &state->render_complete;
    result = vkQueueSubmit(state->queue, 1, &submit, state->frame_fence);
    if (result != VK_SUCCESS) {
        fail_frame_preflight(state->frame_preflight);
        if (resource_fence_value != 0) {
            /* The submit was rejected, so this serial has no GPU use. */
            state->completed_fence_value = resource_fence_value;
            cancel_frame_resource_pin();
            cancel_frame_index_pin();
            cancel_frame_texture_pin();
            collect_retired_resources();
        } else {
            cancel_frame_resource_pin();
            cancel_frame_index_pin();
            cancel_frame_texture_pin();
        }
        state->initialized = false;
        state->frame_open = false;
        return from_vk(result);
    }

    if (resource_fence_value != 0) {
        state->submitted_fence_value = resource_fence_value;
        state->frame_uses_persistent_vertex_buffer = false;
        state->persistent_vertex_count = 0;
        state->frame_resource_reference = Xbox360GpuResourceRegistry::Reference();
        state->frame_uses_index_buffer = false;
        state->persistent_index_count = 0;
        state->frame_index_resource_reference = Xbox360GpuResourceRegistry::Reference();
        state->frame_uses_texture = false;
        state->textured_vertex_count = 0;
        state->frame_texture_reference = Xbox360GpuResourceRegistry::Reference();
    }
    state->submission_pending = true;

    VkPresentInfoKHR present;
    memset(&present, 0, sizeof(present));
    present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &state->render_complete;
    present.swapchainCount = 1;
    present.pSwapchains = &state->swapchain;
    present.pImageIndices = &state->image_index;
    result = vkQueuePresentKHR(state->queue, &present);
    if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR) {
        /* Queue idle is deliberate in this first slice: it guarantees that
         * presentation no longer owns the binary semaphore pair and that every
         * resource serial can be retired deterministically. */
        const VkResult idle_result = vkQueueWaitIdle(state->queue);
        state->frame_open = false;
        if (idle_result != VK_SUCCESS) {
            fail_frame_preflight(state->frame_preflight);
            state->initialized = false;
            return from_vk(idle_result);
        }
        state->submission_pending = false;
        state->completed_fence_value = state->submitted_fence_value;
        collect_retired_resources();
        if (state->frame_preflight.mark_submitted() !=
                Xbox360GpuFramePreflight::RESULT_OK) {
            state->initialized = false;
            return RESULT_SUBMISSION_FAILED;
        }
        return RESULT_OK;
    }

    /* A failed present may leave a signaled binary semaphore or queued resource
     * alive. Keep all marked revisions retained until shutdown performs teardown. */
    fail_frame_preflight(state->frame_preflight);
    state->initialized = false;
    state->frame_open = false;
    return from_vk(result);
}

void Xbox360Vulkan4xenonGpuDevice::abort_frame() {
    if (!state) return;
    cancel_frame_resource_pin();
    cancel_frame_index_pin();
    cancel_frame_texture_pin();
    fail_frame_preflight(state->frame_preflight);
    state->vertex_count = 0;
    state->persistent_vertex_count = 0;
    state->persistent_index_count = 0;
    state->textured_vertex_count = 0;
    state->affine_vertex_count = 0;
    state->frame_uses_affine = false;
    state->clear_set = false;
    state->frame_rejected = true;
    state->frame_open = false;
}

Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::wait_idle(uint32_t timeout_ms) {
    if (!state || state->device == VK_NULL_HANDLE) return RESULT_INVALID_STATE;
    /* Successful submit_and_present() already waits the queue idle. If that
     * wait failed, the adapter is permanently disabled and the only safe
     * recovery is shutdown; do not turn the caller's timeout into an
     * unbounded device-wide wait. */
    if (state->submission_pending) {
        if (timeout_ms == 0) return RESULT_SUBMISSION_FAILED;
        const uint64_t timeout_ns = (uint64_t)timeout_ms * 1000000ull;
        const VkResult fence_result = vkWaitForFences(
                state->device, 1, &state->frame_fence, VK_TRUE, timeout_ns);
        if (fence_result != VK_SUCCESS) return from_vk(fence_result);
        return RESULT_SUBMISSION_FAILED;
    }
    (void)timeout_ms;
    const VkResult idle_result = vkDeviceWaitIdle(state->device);
    if (idle_result == VK_SUCCESS) {
        state->completed_fence_value = state->submitted_fence_value;
        collect_retired_resources();
    }
    return from_vk(idle_result);
}

void Xbox360Vulkan4xenonGpuDevice::shutdown() {
    if (!state) return;
    if (state->device != VK_NULL_HANDLE) {
        /* Teardown is terminal: stop submissions, try to drain the queue, then
         * destroy every child allocation while the VkDevice is still valid.
         * On device loss Vulkan has already stopped useful queue execution. */
        const VkResult idle_result = vkDeviceWaitIdle(state->device);
        if (idle_result == VK_SUCCESS) {
            state->completed_fence_value = state->submitted_fence_value;
            state->submission_pending = false;
        }
        cancel_frame_resource_pin();
        cancel_frame_index_pin();
        cancel_frame_texture_pin();
        for (uint32_t i = 0; i < Xbox360GpuResourceRegistry::MAX_VERSIONS; ++i) {
            destroy_native_vertex_buffer(state->device, &state->persistent_vertex_buffers[i]);
            destroy_native_index_buffer(state->device, &state->persistent_index_buffers[i]);
            destroy_native_texture(state->device, &state->persistent_textures[i]);
        }
        collect_retired_resources();
    }
    if (state->device != VK_NULL_HANDLE) {
        if (state->texture_pipeline != VK_NULL_HANDLE)
            vkDestroyPipeline(state->device, state->texture_pipeline, NULL);
        if (state->pipeline != VK_NULL_HANDLE)
            vkDestroyPipeline(state->device, state->pipeline, NULL);
        if (state->texture_pipeline_layout != VK_NULL_HANDLE)
            vkDestroyPipelineLayout(state->device, state->texture_pipeline_layout, NULL);
        if (state->pipeline_layout != VK_NULL_HANDLE)
            vkDestroyPipelineLayout(state->device, state->pipeline_layout, NULL);
        if (state->texture_vertex_shader != VK_NULL_HANDLE)
            vkDestroyShaderModule(state->device, state->texture_vertex_shader, NULL);
        if (state->texture_fragment_shader != VK_NULL_HANDLE)
            vkDestroyShaderModule(state->device, state->texture_fragment_shader, NULL);
        if (state->vertex_shader != VK_NULL_HANDLE)
            vkDestroyShaderModule(state->device, state->vertex_shader, NULL);
        if (state->fragment_shader != VK_NULL_HANDLE)
            vkDestroyShaderModule(state->device, state->fragment_shader, NULL);
        if (state->texture_descriptor_set_layout != VK_NULL_HANDLE)
            vkDestroyDescriptorSetLayout(state->device, state->texture_descriptor_set_layout, NULL);
        if (state->transform_pipeline != VK_NULL_HANDLE)
            vkDestroyPipeline(state->device, state->transform_pipeline, NULL);
        if (state->transform_pipeline_layout != VK_NULL_HANDLE)
            vkDestroyPipelineLayout(state->device, state->transform_pipeline_layout, NULL);
        if (state->transform_vertex_shader != VK_NULL_HANDLE)
            vkDestroyShaderModule(state->device, state->transform_vertex_shader, NULL);
        if (state->transform_descriptor_pool != VK_NULL_HANDLE)
            vkDestroyDescriptorPool(state->device, state->transform_descriptor_pool, NULL);
        if (state->transform_descriptor_set_layout != VK_NULL_HANDLE)
            vkDestroyDescriptorSetLayout(state->device, state->transform_descriptor_set_layout, NULL);
        if (state->mapped_transform_uniforms &&
                state->transform_uniform_memory != VK_NULL_HANDLE)
            vkUnmapMemory(state->device, state->transform_uniform_memory);
        if (state->transform_uniform_buffer != VK_NULL_HANDLE)
            vkDestroyBuffer(state->device, state->transform_uniform_buffer, NULL);
        if (state->transform_uniform_memory != VK_NULL_HANDLE)
            vkFreeMemory(state->device, state->transform_uniform_memory, NULL);
        for (uint32_t i = 0; i < state->image_count; ++i) {
            if (state->framebuffers[i] != VK_NULL_HANDLE)
                vkDestroyFramebuffer(state->device, state->framebuffers[i], NULL);
            if (state->color_views[i] != VK_NULL_HANDLE)
                vkDestroyImageView(state->device, state->color_views[i], NULL);
        }
        if (state->render_pass != VK_NULL_HANDLE)
            vkDestroyRenderPass(state->device, state->render_pass, NULL);
        if (state->depth_view != VK_NULL_HANDLE)
            vkDestroyImageView(state->device, state->depth_view, NULL);
        if (state->depth_image != VK_NULL_HANDLE)
            vkDestroyImage(state->device, state->depth_image, NULL);
        if (state->depth_memory != VK_NULL_HANDLE)
            vkFreeMemory(state->device, state->depth_memory, NULL);
        if (state->mapped_vertices && state->vertex_memory != VK_NULL_HANDLE)
            vkUnmapMemory(state->device, state->vertex_memory);
        if (state->vertex_buffer != VK_NULL_HANDLE)
            vkDestroyBuffer(state->device, state->vertex_buffer, NULL);
        if (state->vertex_memory != VK_NULL_HANDLE)
            vkFreeMemory(state->device, state->vertex_memory, NULL);
        if (state->frame_fence != VK_NULL_HANDLE)
            vkDestroyFence(state->device, state->frame_fence, NULL);
        if (state->image_acquired != VK_NULL_HANDLE)
            vkDestroySemaphore(state->device, state->image_acquired, NULL);
        if (state->render_complete != VK_NULL_HANDLE)
            vkDestroySemaphore(state->device, state->render_complete, NULL);
        if (state->command_pool != VK_NULL_HANDLE)
            vkDestroyCommandPool(state->device, state->command_pool, NULL);
        if (state->swapchain != VK_NULL_HANDLE)
            vkDestroySwapchainKHR(state->device, state->swapchain, NULL);
        vkDestroyDevice(state->device, NULL);
        state->device = VK_NULL_HANDLE;
    }
    if (state->surface != VK_NULL_HANDLE && state->instance != VK_NULL_HANDLE)
        vkDestroySurfaceKHR(state->instance, state->surface, NULL);
    if (state->instance != VK_NULL_HANDLE)
        vkDestroyInstance(state->instance, NULL);
    delete state;
    state = NULL;
    capabilities = Capabilities();
}

uint32_t Xbox360Vulkan4xenonGpuDevice::recorded_vertex_count() const {
    if (!state) return 0;
    if (state->frame_uses_affine) return state->affine_vertex_count;
    if (state->frame_uses_texture) return state->textured_vertex_count;
    if (state->frame_uses_persistent_vertex_buffer) return state->persistent_vertex_count;
    if (state->frame_uses_index_buffer) return state->persistent_index_count;
    return state->vertex_count;
}

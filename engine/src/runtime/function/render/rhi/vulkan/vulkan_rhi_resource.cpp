//
// vulkan_rhi_resource.cpp (Vulkan RHI implementation split by responsibility)
//

#include "vulkan_rhi.h"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <set>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/window_system.h"

namespace Coconut {

    void VulkanRHI::createAssetAllocator() {
        LOG_INFO("");
        VmaVulkanFunctions vulkanFunctions    = {};
        vulkanFunctions.vkGetInstanceProcAddr = &vkGetInstanceProcAddr;
        vulkanFunctions.vkGetDeviceProcAddr   = &vkGetDeviceProcAddr;

        VmaAllocatorCreateInfo allocatorCreateInfo = {};
        allocatorCreateInfo.vulkanApiVersion       = m_vulkan_api_version;
        allocatorCreateInfo.physicalDevice         = m_physical_device;
        allocatorCreateInfo.device                 = m_device;
        allocatorCreateInfo.instance               = m_instance;
        allocatorCreateInfo.pVulkanFunctions       = &vulkanFunctions;

        vmaCreateAllocator(&allocatorCreateInfo, &m_assets_allocator);
    }


    bool VulkanRHI::createImageVMA(vk::ImageCreateInfo &info, VmaMemoryUsage memory_usage, vk::Image &image,
        VmaAllocation&allocation) {

        // 1. VMA allocation info
        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = memory_usage;

        VkImage vkImage = VK_NULL_HANDLE;

        // 2. 调用 VMA
        VkResult result = vmaCreateImage(
            m_assets_allocator,
            reinterpret_cast<VkImageCreateInfo*>(&info),
            &allocInfo,
            &vkImage,
            &allocation,
            nullptr
        );

        if (result != VK_SUCCESS) {
            LOG_INFO("Failed to create image");
            return false;
        }

        // 3. 转回 vulkan-hpp handle
        image = vk::Image(vkImage);
        LOG_INFO("Success to create image");

        return true;

    }



    vk::ImageView VulkanRHI::createImageView(vk::ImageViewCreateInfo &info) {
        return  m_device.createImageView(info);
    }


    vk::DescriptorPool VulkanRHI::getDescriptorPool() {
        return m_descriptor_pool;
    }


    bool VulkanRHI::allocateDescriptorSets(
            const vk::DescriptorSetAllocateInfo& dst_set_allocate_info,
            vk::DescriptorSet&                   descriptor_set) {

        // pool 耗尽时 vulkan-hpp 会抛异常 (不会返回空 vector),
        // 必须捕获, 否则进程直接终止。
        try {
            std::vector<vk::DescriptorSet> descriptor_sets =
                m_device.allocateDescriptorSets(dst_set_allocate_info);

            if (descriptor_sets.empty()) {
                LOG_ERROR("allocateDescriptorSets failed: empty result");
                return false;
            }

            descriptor_set = descriptor_sets[0];
            return true;
        } catch (const vk::SystemError& err) {
            LOG_ERROR("allocateDescriptorSets failed: {}", err.what());
            descriptor_set = nullptr;
            return false;
        }
    }


    void VulkanRHI::freeDescriptorSets(std::vector<vk::DescriptorSet>& descriptor_sets) {
        if (descriptor_sets.empty() || !m_descriptor_pool || !m_device) {
            descriptor_sets.clear();
            return;
        }

        // 过滤空句柄, 避免 vkFreeDescriptorSets 收到 VK_NULL_HANDLE
        std::vector<vk::DescriptorSet> valid_sets;
        valid_sets.reserve(descriptor_sets.size());
        for (vk::DescriptorSet descriptor_set : descriptor_sets) {
            if (descriptor_set) {
                valid_sets.push_back(descriptor_set);
            }
        }

        if (!valid_sets.empty()) {
            try {
                (void)m_device.freeDescriptorSets(m_descriptor_pool, valid_sets);
            } catch (const vk::SystemError& err) {
                LOG_WARN("freeDescriptorSets failed: {}", err.what());
            }
        }

        descriptor_sets.clear();
    }


    void VulkanRHI::createBufferVMA(
        vk::DeviceSize       size,
        vk::BufferUsageFlags usage,
        VmaMemoryUsage       memoryUsage,
        vk::Buffer&          buffer,
        VmaAllocation&       allocation)
    {
        // 1. 填 buffer 描述
        vk::BufferCreateInfo bufferInfo{};
        bufferInfo.size        = size;
        bufferInfo.usage       = usage;
        bufferInfo.sharingMode = vk::SharingMode::eExclusive;

        // 2. 填分配策略
        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = memoryUsage;

        // 3. 调 VMA 创建
        VkBuffer           cBuffer = VK_NULL_HANDLE;
        VkBufferCreateInfo cBufferInfo = static_cast<VkBufferCreateInfo>(bufferInfo);

        if (vmaCreateBuffer(m_assets_allocator, &cBufferInfo, &allocInfo, &cBuffer, &allocation, nullptr) != VK_SUCCESS)
        {
            throw std::runtime_error("failed to create buffer with VMA!");
        }
        buffer = cBuffer;
    }


    void VulkanRHI::destroyBuffer(vk::Buffer& buffer, VmaAllocation& allocation) {
        if (buffer) {
            vmaDestroyBuffer(m_assets_allocator, buffer, allocation);
            buffer     = nullptr;
            allocation = nullptr;
        }
    }


    void VulkanRHI::destroyImage(vk::Image& image, VmaAllocation& allocation) {
        if (image) {
            vmaDestroyImage(m_assets_allocator, image, allocation);
            image      = nullptr;
            allocation = nullptr;
        }
    }


    void VulkanRHI::destroyImageView(vk::ImageView& image_view) {
        // image view 由 vk::Device 管理, 与 VMA 无关
        if (image_view && m_device) {
            m_device.destroyImageView(image_view);
            image_view = nullptr;
        }
    }


    void VulkanRHI::cmdMapMemory(VmaAllocation& allocation,void* pdata)
    {
        vmaMapMemory(m_assets_allocator, allocation, &pdata);
    }

    void VulkanRHI::cmdCopyMemory(VmaAllocation& allocation,void* pdata,size_t offset, size_t date_size)
    {
        vmaCopyMemoryToAllocation(m_assets_allocator,pdata,allocation,offset,date_size);
    }


    void VulkanRHI::cmdUnMapMemory(VmaAllocation& allocation)
    {
        vmaUnmapMemory(m_assets_allocator, allocation);
    }


    void VulkanRHI::updateDescriptorSets(const std::vector<vk::WriteDescriptorSet> write_dst_sets) {
        m_device.updateDescriptorSets(static_cast<uint32_t>(write_dst_sets.size()), write_dst_sets.data(), 0, nullptr);

    }



    vk::Sampler VulkanRHI::getOrCreateDefaultSampler(RHIDefaultSamplerType type) {
        if (type == Default_Sampler_Linear) {
            if (m_linear_sampler == nullptr) {
                m_linear_sampler = VulkanUtil::getOrCreateLinearSampler(m_physical_device, m_device);
            }
            return m_linear_sampler;
        }

        if (type == Default_Sampler_Shadow) {
            if (m_shadow_sampler == nullptr) {
                m_shadow_sampler = VulkanUtil::getOrCreateShadowSampler(m_physical_device, m_device);
            }
            return m_shadow_sampler;
        }

        if (m_nearest_sampler == nullptr) {
            m_nearest_sampler = VulkanUtil::getOrCreateNearestSampler(m_physical_device, m_device);
        }
        return m_nearest_sampler;
    }


    void* VulkanRHI::mapBuffer(VmaAllocation allocation) {
        void* mapped_data = nullptr;
        vmaMapMemory(m_assets_allocator, allocation, &mapped_data);
        return mapped_data;
    }


    void VulkanRHI::unmapBuffer(VmaAllocation allocation) {
        vmaUnmapMemory(m_assets_allocator, allocation);
    }


    void VulkanRHI::flushBuffer(VmaAllocation allocation, vk::DeviceSize offset, vk::DeviceSize size) {
        // size 传 VK_WHOLE_SIZE 时由 VMA 负责对齐, 避免非一致性内存的 range 对齐问题
        vmaFlushAllocation(m_assets_allocator, allocation, offset, size);
    }


    void VulkanRHI::mapBufferMemory(VmaAllocation allocation, const void *data, size_t size) {

        void* mappedData = nullptr;
        vmaMapMemory(m_assets_allocator, allocation, &mappedData);
        memcpy(mappedData, data, size);
        // 非一致性内存必须 flush, 否则 GPU 可能读到旧数据
        vmaFlushAllocation(m_assets_allocator, allocation, 0, VK_WHOLE_SIZE);
        vmaUnmapMemory(m_assets_allocator, allocation);

    }

}  // namespace Coconut

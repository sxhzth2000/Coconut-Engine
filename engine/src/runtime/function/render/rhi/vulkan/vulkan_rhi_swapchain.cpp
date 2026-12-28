//
// vulkan_rhi_swapchain.cpp (Vulkan RHI implementation split by responsibility)
//

#include "vulkan_rhi.h"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <set>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/window_system.h"

namespace Coconut {

    void VulkanRHI::createSwapChain() {
        auto support       = querySwapChainSupport(m_physical_device);
        auto surfaceFormat = chooseSwapSurfaceFormat(support.formats);
        auto presentMode   = chooseSwapPresentMode(support.presentModes);
        auto extent        = chooseSwapExtent(support.capabilities, m_window);

        LOG_INFO(
            "minImageCount:{0},maxImageCount:{1}",
            support.capabilities.minImageCount,
            support.capabilities.maxImageCount)

        uint32_t imageCount = support.capabilities.minImageCount + 1;

        if (support.capabilities.maxImageCount > 0 && imageCount > support.capabilities.maxImageCount)
        {
            imageCount = support.capabilities.maxImageCount;
        }

        vk::SwapchainCreateInfoKHR createInfo;
        createInfo.surface          = m_surface;
        createInfo.minImageCount    = imageCount;
        createInfo.imageFormat      = surfaceFormat.format;
        createInfo.imageColorSpace  = surfaceFormat.colorSpace;
        createInfo.imageExtent      = extent;
        createInfo.imageArrayLayers = 1;
        createInfo.imageUsage       = vk::ImageUsageFlagBits::eColorAttachment;

#ifndef NDEBUG
        std::cout << "SwapChainImageCount: " << imageCount << "\n";
#endif

        uint32_t queueFamilyIndices[] = {
            m_queue_indices.graphics_family.value(), m_queue_indices.present_family.value()};

        if (m_queue_indices.graphics_family != m_queue_indices.present_family)
        {
            createInfo.imageSharingMode      = vk::SharingMode::eConcurrent;
            createInfo.queueFamilyIndexCount = 2;
            createInfo.pQueueFamilyIndices   = queueFamilyIndices;
        }
        else
        {
            createInfo.imageSharingMode = vk::SharingMode::eExclusive;
        }

        createInfo.preTransform   = support.capabilities.currentTransform;
        createInfo.compositeAlpha = vk::CompositeAlphaFlagBitsKHR::eOpaque;
        createInfo.presentMode    = presentMode;
        createInfo.clipped        = true;
        createInfo.oldSwapchain   = nullptr;

        m_swapchain = m_device.createSwapchainKHR(createInfo);

        m_swapchain_image_format = surfaceFormat.format;
        m_swapchain_extent       = extent;

        // 初始化时同步基准尺寸, 避免首次 resize 被误判为"尺寸未变"
        m_last_reported_extent = extent;

        LOG_INFO("present mode: {}, swapchain images: {}", vk::to_string(presentMode), imageCount);

        // 动态 viewport / scissor 的初始值, 之后每帧在 prepareContext 中刷新
        m_viewport = vk::Viewport(0.0f, 0.0f, static_cast<float>(m_swapchain_extent.width),
                                  static_cast<float>(m_swapchain_extent.height), 0.0f, 1.0f);
        m_scissor  = vk::Rect2D(vk::Offset2D(0, 0), m_swapchain_extent);

        LOG_INFO("m_swapchain_image_format:{}  extent:{}x{}", to_string(m_swapchain_image_format),
                 m_swapchain_extent.width, m_swapchain_extent.height);

    }


    SwapChainDesc& VulkanRHI::getSwapchainInfo() {

        m_swpachain_desc.image_format = m_swapchain_image_format;
        m_swpachain_desc.extent = m_swapchain_extent;
        m_swpachain_desc.viewport = m_viewport;
        m_swpachain_desc.scissor = m_scissor;
        m_swpachain_desc.image_views = m_swapchain_imageviews;

        return m_swpachain_desc;
    }


    DepthImageDesc VulkanRHI::getDepthImageInfo(uint32_t image_index) {
        DepthImageDesc desc;
        desc.depth_format = m_depth_image_format;

        if (image_index < m_depth_images.size()) {
            desc.depth_image      = m_depth_images[image_index];
            desc.depth_image_view = m_depth_image_views[image_index];
        }

        return desc;
    }


    vk::Format VulkanRHI::findDepthFormat() {
        return findSupportedFormat({vk::Format::eD32Sfloat,vk::Format::eD32SfloatS8Uint,vk::Format::eD24UnormS8Uint},
                                vk::ImageTiling::eOptimal,
                                vk::FormatFeatureFlagBits::eDepthStencilAttachment);
    }


    vk::Format VulkanRHI::findSupportedFormat(const std::vector<vk::Format> &candidates, vk::ImageTiling tiling,
        vk::FormatFeatureFlags feature) {

        for (vk::Format format : candidates) {
            vk::FormatProperties props;
            m_physical_device.getFormatProperties(format, &props);

            if (tiling == vk::ImageTiling::eLinear&&(props.linearTilingFeatures & feature)==feature) {
                return format;
            }
            else if (tiling == vk::ImageTiling::eOptimal&&(props.optimalTilingFeatures&feature)==feature) {
                return format;
            }
        }
        LOG_ERROR("Failed to find supported depth format!");
        return vk::Format::eUndefined;
    }


    void VulkanRHI::createSwapChainImageViews() {

        uint32_t image_count = 0;
        vk::Result count_result = m_device.getSwapchainImagesKHR(m_swapchain, &image_count, nullptr);
        if (count_result != vk::Result::eSuccess || image_count == 0)
        {
            LOG_ERROR("swapchain image count is 0!");
            return;
        }

        m_swapchain_images.resize(image_count);
        auto result = m_device.getSwapchainImagesKHR(m_swapchain, &image_count, m_swapchain_images.data());

        if (result != vk::Result::eSuccess)
        {
            LOG_ERROR("failed to get swapchain images!");
            return;
        }

        m_swapchain_imageviews.resize(image_count);

        for (uint32_t i = 0; i < image_count; i++)
        {
            vk::ImageViewCreateInfo createInfo{};
            createInfo.image      = m_swapchain_images[i];
            createInfo.viewType   = vk::ImageViewType::e2D;
            createInfo.format     = m_swapchain_image_format; // 和 swapchain 格式一致
            createInfo.components = {
                vk::ComponentSwizzle::eIdentity,
                vk::ComponentSwizzle::eIdentity,
                vk::ComponentSwizzle::eIdentity,
                vk::ComponentSwizzle::eIdentity};
            createInfo.subresourceRange.aspectMask     = vk::ImageAspectFlagBits::eColor;
            createInfo.subresourceRange.baseMipLevel   = 0;
            createInfo.subresourceRange.levelCount     = 1;
            createInfo.subresourceRange.baseArrayLayer = 0;
            createInfo.subresourceRange.layerCount     = 1;
            m_swapchain_imageviews[i]                  = m_device.createImageView(createInfo);
        }

        // 每张 image 一个 present 信号量 (避免复用正在被显示引擎占用的信号量)
        vk::SemaphoreCreateInfo semaphore_create_info{};
        m_image_finished_for_presentation_semaphores.resize(image_count);
        for (uint32_t i = 0; i < image_count; i++)
        {
            m_image_finished_for_presentation_semaphores[i] =
                m_device.createSemaphore(semaphore_create_info);
        }

        LOG_INFO("swapchain image views created: {}", m_swapchain_imageviews.size());
    }


    bool VulkanRHI::recreateSwapchain() {

        // 最小化时 framebuffer 为 0x0, 创建 swapchain 会失败, 直接跳过
        vk::Extent2D new_extent{};
        {
            auto support = querySwapChainSupport(m_physical_device);
            if (support.capabilities.currentExtent.width != UINT32_MAX) {
                new_extent = support.capabilities.currentExtent;
            } else {
                int width = 0, height = 0;
                if (m_window) {
                    glfwGetFramebufferSize(m_window, &width, &height);
                }
                if (width == 0 || height == 0) {
                    LOG_INFO("recreateSwapchain skipped: window minimized (0x0)");
                    return false;
                }
                new_extent = vk::Extent2D(
                    std::clamp(static_cast<uint32_t>(width), support.capabilities.minImageExtent.width,
                               support.capabilities.maxImageExtent.width),
                    std::clamp(static_cast<uint32_t>(height), support.capabilities.minImageExtent.height,
                               support.capabilities.maxImageExtent.height));
            }

            if (new_extent.width == 0 || new_extent.height == 0) {
                LOG_INFO("recreateSwapchain skipped: zero extent");
                return false;
            }
        }

        // 1. GPU 与队列必须完全空闲: 旧 swapchain 的 image 可能仍在被读取
        (void)m_device.waitIdle();

        LOG_INFO("recreateSwapchain: {}x{} -> {}x{}", m_swapchain_extent.width,
                 m_swapchain_extent.height, new_extent.width, new_extent.height);

        // 2. 销毁 image 相关资源 (上层会在 generation 变化后重建 G-Buffer/深度等)
        for (vk::ImageView& image_view : m_swapchain_imageviews) {
            if (image_view) {
                m_device.destroyImageView(image_view);
                image_view = nullptr;
            }
        }
        m_swapchain_imageviews.clear();
        m_swapchain_images.clear();

        // present 信号量数量绑定 image 数量, 一并重建
        for (vk::Semaphore& semaphore : m_image_finished_for_presentation_semaphores) {
            if (semaphore) {
                m_device.destroySemaphore(semaphore);
                semaphore = nullptr;
            }
        }
        m_image_finished_for_presentation_semaphores.clear();

        // 深度图也按 image 分配, 一起销毁 (上层会重建)
        for (size_t i = 0; i < m_depth_images.size(); ++i) {
            if (i < m_depth_image_views.size() && m_depth_image_views[i]) {
                m_device.destroyImageView(m_depth_image_views[i]);
                m_depth_image_views[i] = nullptr;
            }
            if (m_depth_images[i] && m_assets_allocator) {
                vmaDestroyImage(m_assets_allocator, m_depth_images[i],
                                i < m_depth_allocations.size() ? m_depth_allocations[i] : nullptr);
                m_depth_images[i] = nullptr;
            }
        }
        m_depth_images.clear();
        m_depth_image_views.clear();
        m_depth_allocations.clear();

        // 3. 销毁旧 swapchain
        if (m_swapchain) {
            m_device.destroySwapchainKHR(m_swapchain);
            m_swapchain = nullptr;
        }

        // 4. 重建 swapchain + image view + 深度
        createSwapChain();
        createSwapChainImageViews();
        createFramebufferImageAndView();

        if (!m_swapchain || m_swapchain_imageviews.empty()) {
            LOG_ERROR("recreateSwapchain failed: swapchain or image views are empty");
            m_swapchain_out_of_date = true;
            return false;
        }

        // 5. generation 自增, 通知上层重建 image 相关资源
        ++m_swapchain_generation;
        m_swapchain_out_of_date = false;

        // 6. 记录本次尺寸。如果重建后尺寸没有变化, 说明是 suboptimal 引起的
        //    (部分驱动在尺寸稳定后仍会返回 suboptimal)。
        //    这种情况下连续重建是无意义的, 用计数器限制频率。
        const bool extent_changed = (new_extent.width  != m_last_reported_extent.width ||
                                     new_extent.height != m_last_reported_extent.height);

        if (extent_changed) {
            m_last_reported_extent          = new_extent;
            m_recreate_without_resize_count = 0;
        } else {
            ++m_recreate_without_resize_count;
            if (m_recreate_without_resize_count > k_max_recreate_without_resize) {
                LOG_WARN("swapchain recreated {} times without extent change; "
                         "suppressing suboptimal-driven recreation",
                         m_recreate_without_resize_count);
                m_swapchain_out_of_date = false;  // 停止连锁重建
            }
        }

        // acquire 与 swapchain image 不同步, 重置到 0 避免越界
        m_current_swapchain_image_index = 0;
        m_current_frame_index           = 0;

        LOG_INFO("recreateSwapchain done: {}x{}, images={}, generation={}",
                 m_swapchain_extent.width, m_swapchain_extent.height,
                 m_swapchain_imageviews.size(), m_swapchain_generation);

        return true;
    }


    void VulkanRHI::createFramebufferImageAndView() {

        // 3 帧缓冲: 每张 swapchain image 一份独立深度, 避免多帧互相覆盖
        const size_t image_count = m_swapchain_imageviews.size();
        if (image_count == 0) {
            LOG_ERROR("createFramebufferImageAndView: swapchain has no images");
            return;
        }

        m_depth_images.resize(image_count);
        m_depth_image_views.resize(image_count);
        m_depth_allocations.resize(image_count);

        for (size_t i = 0; i < image_count; ++i) {
            vk::ImageCreateInfo info{};
            info.imageType = vk::ImageType::e2D;
            info.extent.width = getSwapchainInfo().extent.width;
            info.extent.height = getSwapchainInfo().extent.height;
            info.extent.depth = 1;
            info.mipLevels = 1;
            info.arrayLayers = 1;
            info.format = m_depth_image_format;
            info.tiling = vk::ImageTiling::eOptimal;
            info.initialLayout = vk::ImageLayout::eUndefined;
            info.usage = vk::ImageUsageFlagBits::eDepthStencilAttachment |
                         vk::ImageUsageFlagBits::eInputAttachment |
                         vk::ImageUsageFlagBits::eTransferSrc;
            info.sharingMode = vk::SharingMode::eExclusive;
            info.samples = vk::SampleCountFlagBits::e1;
            info.flags = {};

            if (!createImageVMA(info, VMA_MEMORY_USAGE_GPU_ONLY, m_depth_images[i],
                                m_depth_allocations[i])) {
                LOG_ERROR("failed to create depth image: {}", i);
                continue;
            }

            vk::ImageViewCreateInfo view_info{};
            view_info.viewType = vk::ImageViewType::e2D;
            view_info.image = m_depth_images[i];
            view_info.format = m_depth_image_format;
            view_info.subresourceRange.aspectMask = vk::ImageAspectFlagBits::eDepth;
            view_info.subresourceRange.baseMipLevel = 0;
            view_info.subresourceRange.levelCount = 1;
            view_info.subresourceRange.baseArrayLayer = 0;
            view_info.subresourceRange.layerCount = 1;

            m_depth_image_views[i] = createImageView(view_info);
        }

        LOG_INFO("depth images created: {}", image_count);
    }

}  // namespace Coconut

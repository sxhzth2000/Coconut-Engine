//
// vulkan_rhi.cpp (Vulkan RHI implementation split by responsibility)
//

#include "vulkan_rhi.h"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <set>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/window_system.h"

#define VMA_IMPLEMENTATION
#include "vulkan_util.h"
#include "VulkanMemoryAllocator/include/vk_mem_alloc.h"

namespace Coconut {
    VulkanRHI::~VulkanRHI() {
        // 资源销毁必须严格按"使用顺序的逆序"进行:
        //   device 级资源 -> descriptor pool -> command pool
        //   -> VMA -> swapchain/surface -> device -> debug messenger -> instance
        //
        // 若上层忘记调用 RenderSystem::destroy(), 这里仍会尽力回收,
        // 但依赖 GLFW 窗口仍然存活的资源 (surface) 需要外部保证顺序。
        if (!m_device) {
            // 初始化中途失败: 只可能残留 instance / surface
            if (m_instance) {
                if (m_surface) {
                    m_instance.destroySurfaceKHR(m_surface);
                    m_surface = nullptr;
                }
                if (m_debug_messenger) {
                    m_instance.destroyDebugUtilsMessengerEXT(m_debug_messenger, nullptr, dldi);
                    m_debug_messenger = nullptr;
                }
                m_instance.destroy();
                m_instance = nullptr;
            }
            return;
        }

        // 1. 等待 GPU 空闲, 之后所有资源都可以安全销毁
        (void)m_device.waitIdle();

        // 2. per-frame 同步对象
        for (uint32_t i = 0; i < k_max_frames_in_flight; ++i) {
            if (m_is_frame_in_flight_fences[i]) {
                m_device.destroyFence(m_is_frame_in_flight_fences[i]);
                m_is_frame_in_flight_fences[i] = nullptr;
            }
            if (m_image_available_for_render_semaphores[i]) {
                m_device.destroySemaphore(m_image_available_for_render_semaphores[i]);
                m_image_available_for_render_semaphores[i] = nullptr;
            }
        }

        // 3. present 信号量 (按 swapchain image 分配)
        for (vk::Semaphore& semaphore : m_image_finished_for_presentation_semaphores) {
            if (semaphore) {
                m_device.destroySemaphore(semaphore);
                semaphore = nullptr;
            }
        }
        m_image_finished_for_presentation_semaphores.clear();

        // 4. sampler 不在这里销毁。
        //
        //    m_nearest_sampler / m_linear_sampler 只是 VulkanUtil 静态缓存的别名
        //    (见 getOrCreateDefaultSampler), 同一个 vk::Sampler 被两份指针共享。
        //    如果在 RHI 析构里销毁, VulkanUtil 的 static 指针会悬空,
        //    下次 initialize (例如编辑器重建) 会复用已销毁的句柄。
        //
        //    sampler 由 VulkanUtil 的静态缓存持有, 生命周期等同于进程;
        //    device 销毁时驱动会回收其上的全部对象, 因此这里显式跳过是安全的。
        //    若要支持 device 重建, 需要给 VulkanUtil 增加 resetDeviceCache()。
        m_nearest_sampler = nullptr;
        m_linear_sampler  = nullptr;
        m_shadow_sampler  = nullptr;
        for (auto& entry : m_mipmap_sampler_map) {
            entry.second = nullptr;
        }
        m_mipmap_sampler_map.clear();

        // 5. 深度图 (本类拥有) —— 必须在 VMA 销毁之前
        for (size_t i = 0; i < m_depth_images.size(); ++i) {
            if (m_depth_image_views[i]) {
                m_device.destroyImageView(m_depth_image_views[i]);
                m_depth_image_views[i] = nullptr;
            }
            if (m_depth_images[i] && m_assets_allocator) {
                vmaDestroyImage(m_assets_allocator, m_depth_images[i], m_depth_allocations[i]);
                m_depth_images[i] = nullptr;
            }
        }
        m_depth_images.clear();
        m_depth_image_views.clear();
        m_depth_allocations.clear();

        // 6. swapchain image view (image 由 swapchain 拥有, 只销毁 view)
        for (vk::ImageView& image_view : m_swapchain_imageviews) {
            if (image_view) {
                m_device.destroyImageView(image_view);
                image_view = nullptr;
            }
        }
        m_swapchain_imageviews.clear();
        m_swapchain_images.clear();

        // 7. swapchain
        if (m_swapchain) {
            m_device.destroySwapchainKHR(m_swapchain);
            m_swapchain = nullptr;
        }

        // 8. descriptor pool / command pool
        if (m_descriptor_pool) {
            m_device.destroyDescriptorPool(m_descriptor_pool);
            m_descriptor_pool = nullptr;
        }
        if (m_command_pool) {
            m_device.destroyCommandPool(m_command_pool);
            m_command_pool = nullptr;
        }
        m_command_buffers.clear();

        // 9. VMA 分配器 —— 必须在所有 VMA 资源销毁之后
        if (m_assets_allocator) {
            vmaDestroyAllocator(m_assets_allocator);
            m_assets_allocator = nullptr;
        }

        // 10. sampler: 销毁并清空 VulkanUtil 的静态缓存
        //
        //     sampler 是 device 的子对象, 如果不显式 destroy,
        //     vkDestroyDevice 时验证层会报 VUID-vkDestroyDevice-device-05137。
        //     (m_nearest_sampler / m_linear_sampler 只是静态缓存的别名, 不重复销毁)
        VulkanUtil::resetSamplerCache(m_device);

        // 11. device
        m_device.destroy();
        m_device = nullptr;

        // 11. surface (依赖 GLFW 窗口, 需在窗口销毁前)
        if (m_surface) {
            m_instance.destroySurfaceKHR(m_surface);
            m_surface = nullptr;
        }

        // 12. debug messenger
        if (m_debug_messenger) {
            m_instance.destroyDebugUtilsMessengerEXT(m_debug_messenger, nullptr, dldi);
            m_debug_messenger = nullptr;
        }

        // 13. instance
        if (m_instance) {
            m_instance.destroy();
            m_instance = nullptr;
        }

        LOG_INFO("VulkanRHI destroyed");
    }


    void VulkanRHI::initialize(RHIInitInfo init_info) {
        {
            LOG_INFO("vulkan_rhi_init!");
            m_window_system=init_info.window_system;
            m_window = m_window_system->getWindow();

            createInstance();
            setDebugMessenger();
            createWindowSurface();
            initializePhysicalDevice();
            createLogicalDevice();
        }

        initRenderPipeline();

    }


    void VulkanRHI::initRenderPipeline() {
        createCommandPool();
        createCommandBuffers();
        createSyncPrimitives();
        createDescriptorPool();
        createSwapChain();
        createSwapChainImageViews();
        createAssetAllocator();
        createFramebufferImageAndView();
    }


    bool VulkanRHI::prepareContext() {
        // 1. 等待当前帧的 fence, 保证 GPU 已经用完上一帧的命令缓冲
        const vk::Result wait_result =
            m_device.waitForFences(1, &m_is_frame_in_flight_fences[m_current_frame_index], vk::True,
                                   UINT64_MAX);
        if (wait_result != vk::Result::eSuccess) {
            LOG_ERROR("waitForFences failed: {}", vk::to_string(wait_result));
            return false;
        }

        // 2. 获取下一张 swapchain image
        uint32_t image_index = 0;
        vk::Result acquire_result = m_device.acquireNextImageKHR(
            m_swapchain, UINT64_MAX, m_image_available_for_render_semaphores[m_current_frame_index],
            vk::Fence(), &image_index);

        // 只有 eErrorOutOfDateKHR 表示图像不可用、必须重建。
        //
        // 注意: eSuboptimalKHR 表示"图像拿到了, 但当前 swapchain 已不理想"
        // (通常是尺寸刚变化)。此时信号量已触发、image 已 acquire,
        // 如果直接返回而不 reset fence, 下一帧 waitForFences 会永久等待 (死锁)。
        // 因此 suboptimal 仍然正常渲染本帧, 只标记让下一帧重建。
        if (acquire_result == vk::Result::eErrorOutOfDateKHR) {
            m_swapchain_out_of_date = true;
            LOG_INFO("acquireNextImage: swapchain out of date, defer to recreate");
            return false;
        }

        if (acquire_result != vk::Result::eSuccess &&
            acquire_result != vk::Result::eSuboptimalKHR) {
            LOG_ERROR("acquireNextImage failed: {}", vk::to_string(acquire_result));
            return false;
        }

        // suboptimal: 本帧照常渲染, 但让下一帧重建以获得更合适的 swapchain
        if (acquire_result == vk::Result::eSuboptimalKHR) {
            m_swapchain_out_of_date = true;
        } else {
            m_swapchain_out_of_date = false;
        }

        m_current_swapchain_image_index = image_index;

        // 3. 只有拿到 image 之后才能 reset fence
        (void)m_device.resetFences(1, &m_is_frame_in_flight_fences[m_current_frame_index]);

        // 4. 开始录制
        m_current_command_buffer = m_command_buffers[m_current_frame_index];
        m_current_command_buffer.reset();
        vk::CommandBufferBeginInfo begin_info{};
        begin_info.flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit;
        m_current_command_buffer.begin(begin_info);

        // 5. 更新 viewport / scissor (pipline 使用动态状态)
        m_viewport = vk::Viewport(0.0f, 0.0f, static_cast<float>(m_swapchain_extent.width),
                                  static_cast<float>(m_swapchain_extent.height), 0.0f, 1.0f);
        m_scissor  = vk::Rect2D(vk::Offset2D(0, 0), m_swapchain_extent);

        return true;
    }


    void VulkanRHI::waitIdle() {
        if (m_device) {
            (void)m_device.waitIdle();
        }
    }


    bool VulkanRHI::submitRendering() {
        m_current_command_buffer.end();

        // 每张 swapchain image 使用独立的 present 信号量
        if (m_current_swapchain_image_index >=
            m_image_finished_for_presentation_semaphores.size()) {
            LOG_ERROR("invalid swapchain image index for semaphore: {}",
                      m_current_swapchain_image_index);
            return false;
        }

        vk::Semaphore& render_finished_semaphore =
            m_image_finished_for_presentation_semaphores[m_current_swapchain_image_index];

        vk::PipelineStageFlags wait_stage = vk::PipelineStageFlagBits::eColorAttachmentOutput;

        vk::SubmitInfo submit_info{};
        submit_info.waitSemaphoreCount   = 1;
        submit_info.pWaitSemaphores      = &m_image_available_for_render_semaphores[m_current_frame_index];
        submit_info.pWaitDstStageMask    = &wait_stage;
        submit_info.commandBufferCount   = 1;
        submit_info.pCommandBuffers      = &m_current_command_buffer;
        submit_info.signalSemaphoreCount = 1;
        submit_info.pSignalSemaphores    = &render_finished_semaphore;

        (void)m_graphics_queue.submit(1, &submit_info, m_is_frame_in_flight_fences[m_current_frame_index]);

        vk::PresentInfoKHR present_info{};
        present_info.waitSemaphoreCount = 1;
        present_info.pWaitSemaphores    = &render_finished_semaphore;
        present_info.swapchainCount     = 1;
        present_info.pSwapchains        = &m_swapchain;
        present_info.pImageIndices      = &m_current_swapchain_image_index;

        // presentKHR 在 out-of-date / suboptimal 时会抛出异常而不是返回错误码
        bool ok = true;
        try {
            vk::Result present_result = m_present_queue.presentKHR(present_info);
            if (present_result == vk::Result::eSuboptimalKHR) {
                m_swapchain_out_of_date = true;
            } else if (present_result != vk::Result::eSuccess) {
                LOG_ERROR("present failed: {}", vk::to_string(present_result));
                ok = false;
            }
        } catch (const vk::OutOfDateKHRError&) {
            // 窗口尺寸变化后的正常路径: 标记并让上层重建
            m_swapchain_out_of_date = true;
            LOG_INFO("present: swapchain out of date, defer to recreate");
        } catch (const vk::SystemError& err) {
            LOG_ERROR("present failed: {}", err.what());
            ok = false;
        }

        m_current_frame_index = (m_current_frame_index + 1) % k_max_frames_in_flight;

        return ok;
    }



    vk::CommandBuffer VulkanRHI::getCurrentCommandBuffer() {

        return m_current_command_buffer;
    };



}  // namespace Coconut

//
// MainCameraPass: 生命周期、swapchain 重建与三 subpass 调度
//

#include "main_camera_pass.h"

#include <algorithm>
#include <array>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/common/render_common.h"
#include "runtime/function/render/common/render_mesh.h"
#include "runtime/function/render/resource/render_resource.h"
#include "runtime/function/render/rhi/vulkan/vulkan_rhi.h"

namespace Coconut {

    void MainCameraPass::init(const RenderPassInitInfo* init_info) {
        LOG_INFO("main camera pass init begin");

        RenderPass::init(init_info);

        if (!m_rhi) {
            LOG_ERROR("rhi is null!");
            return;
        }

        setupAttachments();
        setupRenderPass();

        setupDescriptorSetLayout();

        setupPipeline();

        initRingBuffer();
        setupDescriptorSet();
        setupSwapchainFramebuffers();

        LOG_INFO("main camera pass init end");
    }


    // =========================================================================
    // destroy
    //
    // 销毁顺序与创建顺序严格相反:
    //   framebuffer -> descriptor set (归还 pool) -> pipeline
    //   -> descriptor set layout -> render pass -> G-Buffer attachments
    // =========================================================================
    void MainCameraPass::destroy() {
        if (!m_rhi) {
            return;
        }

        LOG_INFO("MainCameraPass::destroy start");

        // 1. framebuffer (依赖 render pass 与 attachments)
        for (vk::Framebuffer& framebuffer : m_swap_chain_framebuffers) {
            m_rhi->destroyFramebuffer(framebuffer);
        }
        m_swap_chain_framebuffers.clear();

        // 2. descriptor set 必须在销毁其 layout 之前归还到 pool,
        //    否则 vkDestroyDescriptorSetLayout 会因为仍被 set 引用而违反规范。
        m_rhi->freeDescriptorSets(m_lighting_descriptor_sets);
        for (Descriptor& descriptor : m_descriptors) {
            if (descriptor.descriptor_set) {
                std::vector<vk::DescriptorSet> one{descriptor.descriptor_set};
                m_rhi->freeDescriptorSets(one);
            }
        }

        // 3. graphics pipeline 与 pipeline layout (引用 descriptor set layout)
        for (RenderPipelineBase& pipeline : m_render_pipelines) {
            m_rhi->destroyPipeline(pipeline.pipeline);
            m_rhi->destroyPipelineLayout(pipeline.layout);
        }
        m_render_pipelines.clear();

        // 4. descriptor set layout
        for (Descriptor& descriptor : m_descriptors) {
            m_rhi->destroyDescriptorSetLayout(descriptor.layout);
            descriptor.descriptor_set = nullptr;
        }
        m_descriptors.clear();

        // 5. render pass
        m_rhi->destroyRenderPass(m_framebuffer.render_pass);

        // 6. G-Buffer attachments (每张 swapchain image 各一套)
        for (FramebufferAttachment& attachment : m_gbuffer_attachments) {
            m_rhi->destroyImageView(attachment.view);
            m_rhi->destroyImage(attachment.image, attachment.allocation);
        }
        m_gbuffer_attachments.clear();

        // 6. 模板附件与 lighting descriptor set 句柄
        for (FramebufferAttachment& attachment : m_framebuffer.attachments) {
            attachment.view       = nullptr;
            attachment.image      = nullptr;
            attachment.allocation = nullptr;
        }
        m_framebuffer.attachments.clear();

        for (vk::DescriptorSet& descriptor_set : m_lighting_descriptor_sets) {
            descriptor_set = nullptr;  // 属于 descriptor pool
        }
        // 归还到 pool (pool 销毁时也会统一回收, 这里提前释放更干净)
        m_rhi->freeDescriptorSets(m_lighting_descriptor_sets);

        // 注意: 深度图 (m_depth_images) 由 VulkanRHI 拥有, 不在这里销毁。
        //       storage buffer 由 RenderResource 拥有, 也不在这里销毁。

        m_global_render_resource = nullptr;

        LOG_INFO("MainCameraPass::destroy end");
    }


    // =========================================================================
    // swapchain 重建
    //
    // 与 swapchain image 绑定的资源必须整体重建:
    //   G-Buffer attachments / framebuffer / deferred lighting descriptor set
    //
    // 不重建的: render pass / descriptor set layout / pipeline / 材质 (与 image 无关)
    // 由 RHI 重建的: swapchain image view / 深度图
    // =========================================================================
    void MainCameraPass::recreateSwapchainResources() {
        if (!m_rhi) {
            return;
        }

        LOG_INFO("MainCameraPass::recreateSwapchainResources start");

        // 1. 释放旧的 framebuffer (引用旧的 G-Buffer view 与 swapchain image view)
        for (vk::Framebuffer& framebuffer : m_swap_chain_framebuffers) {
            m_rhi->destroyFramebuffer(framebuffer);
        }
        m_swap_chain_framebuffers.clear();

        // 2. 释放旧的 G-Buffer attachments
        for (FramebufferAttachment& attachment : m_gbuffer_attachments) {
            m_rhi->destroyImageView(attachment.view);
            m_rhi->destroyImage(attachment.image, attachment.allocation);
        }
        m_gbuffer_attachments.clear();

        // 3. 旧的 deferred lighting descriptor set 需要归还到 pool。
        //    它们绑定旧的 G-Buffer / 深度 image view, 不能复用, 但必须先释放,
        //    否则每次重建都泄漏一组 descriptor, 若干次后 pool 耗尽。
        m_rhi->freeDescriptorSets(m_lighting_descriptor_sets);

        // 4. 按新尺寸重建
        setupAttachments();
        setupGbufferLightingDescriptorSet();
        setupFrameBufferDescriptorSet();
        setupSwapchainFramebuffers();

        LOG_INFO("MainCameraPass::recreateSwapchainResources end ({}x{})",
                 m_rhi->getSwapchainInfo().extent.width, m_rhi->getSwapchainInfo().extent.height);
    }


    // =========================================================================
    // draw
    // =========================================================================
    void MainCameraPass::setShadowResources(vk::ImageView view, vk::Sampler sampler) {
        m_shadow_map_view    = view;
        m_shadow_map_sampler = sampler;
    }


    void MainCameraPass::updateRuntimeDescriptors() {
        if (!m_rhi || !m_global_render_resource) {
            return;
        }

        // 环境贴图重新加载后, lighting descriptor 的 binding 5 需要重绑到新贴图。
        // 这些 descriptor set 可能仍被在飞帧的 command buffer 引用,
        // 更新前必须等待 GPU 完成 (否则 VUID-vkUpdateDescriptorSets-None-03047)。
        if (m_global_render_resource->_environment_generation !=
            m_last_environment_generation) {
            m_rhi->waitIdle();
            setupFrameBufferDescriptorSet();
            m_last_environment_generation = m_global_render_resource->_environment_generation;
        }

        // 运行时追加的材质 (如 Load Model / Load 场景) 需要新 descriptor set。
        // 分配的是全新 set, 不触碰在用的 set, 无需 waitIdle。
        refreshMaterialDescriptors();
    }


    void MainCameraPass::draw(uint32_t image_index, uint32_t frame_index) {
        if (image_index >= m_swap_chain_framebuffers.size()) {
            LOG_ERROR("invalid swapchain image index: {}", image_index);
            return;
        }

        // 注意: descriptor 更新已在 updateRuntimeDescriptors() 中于命令录制前完成,
        // 这里不能再调用, 否则会触发 VUID-vkUpdateDescriptorSets-None-03047。

        vk::CommandBuffer command_buffer = m_rhi->getCurrentCommandBuffer();

        vk::RenderPassBeginInfo render_pass_begin_info{};
        render_pass_begin_info.renderPass  = m_framebuffer.render_pass;
        render_pass_begin_info.framebuffer = m_swap_chain_framebuffers[image_index];
        render_pass_begin_info.renderArea.offset = vk::Offset2D(0, 0);
        render_pass_begin_info.renderArea.extent = m_rhi->getSwapchainInfo().extent;

        std::array<vk::ClearValue, _main_camera_pass_attachment_count> clear_values{};
        clear_values[_main_camera_pass_gbuffer_a].color        = vk::ClearColorValue(0.0f, 0.0f, 0.0f, 0.0f);
        clear_values[_main_camera_pass_gbuffer_b].color        = vk::ClearColorValue(0.0f, 0.0f, 0.0f, 0.0f);
        clear_values[_main_camera_pass_gbuffer_c].color        = vk::ClearColorValue(0.0f, 0.0f, 0.0f, 0.0f);
        clear_values[_main_camera_pass_depth].depthStencil     = vk::ClearDepthStencilValue(1.0f, 0);
        clear_values[_main_camera_pass_swap_chain_image].color = vk::ClearColorValue(0.0f, 0.0f, 0.0f, 1.0f);

        render_pass_begin_info.clearValueCount =
            static_cast<uint32_t>(clear_values.size());
        render_pass_begin_info.pClearValues = clear_values.data();

        m_rhi->cmdBeginRenderPass(command_buffer, render_pass_begin_info);

        const vk::Viewport viewport = m_rhi->getSwapchainInfo().viewport;
        const vk::Rect2D   scissor  = m_rhi->getSwapchainInfo().scissor;
        m_rhi->cmdSetViewport(command_buffer, viewport);
        m_rhi->cmdSetScissor(command_buffer, scissor);

        // subpass 0: g-buffer
        drawMeshGbuffer(image_index, frame_index);

        // subpass 1: deferred lighting
        command_buffer.nextSubpass(vk::SubpassContents::eInline);
        m_rhi->cmdSetViewport(command_buffer, viewport);
        m_rhi->cmdSetScissor(command_buffer, scissor);
        drawDeferredLighting(image_index, frame_index);

        // subpass 2: forward lighting (透明材质, 叠加在延迟光照结果之上)
        command_buffer.nextSubpass(vk::SubpassContents::eInline);
        m_rhi->cmdSetViewport(command_buffer, viewport);
        m_rhi->cmdSetScissor(command_buffer, scissor);
        drawForwardTransparent(image_index, frame_index);

        command_buffer.endRenderPass();
    }



}  // namespace Coconut

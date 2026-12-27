//
// Created by TanHao on 2025/12/24.
//

#include "main_camera_pass.h"

#include <algorithm>
#include <array>

#include "../render_mehs.h"
#include "runtime/core/base/macro.h"
#include "runtime/function/render/interface/vulkan/vulkan_rhi.h"
#include "runtime/function/render/render_common.h"
#include "runtime/function/render/render_resource.h"

namespace Coconut {

    namespace {
        // 与 G-Buffer 附件一一对应
        constexpr vk::Format k_gbuffer_a_format = vk::Format::eR8G8B8A8Unorm;  // world normal + AO
        constexpr vk::Format k_gbuffer_b_format = vk::Format::eR8G8B8A8Unorm;  // metallic / roughness / specular
        constexpr vk::Format k_gbuffer_c_format = vk::Format::eR8G8B8A8Srgb;   // albedo

        // 说明: 透明/不透明的分流已移到 ECS 侧
        // (RenderScene::collectDrawCalls 按 submesh 材质的 alpha_mode 分到
        //  _transparent_draw_calls), 这里不再需要按 alpha_mode 判定。
    }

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

    void MainCameraPass::refreshMaterialDescriptors() {
        if (!m_rhi || !m_global_render_resource) {
            return;
        }

        // 只处理还没有 descriptor set 的材质 (新追加的)
        auto& materials = m_global_render_resource->_materials;

        for (MaterialRenderResource& material : materials) {
            if (material._descriptor_set) {
                continue;
            }

            vk::DescriptorSetAllocateInfo allocate_info{};
            allocate_info.descriptorPool     = m_rhi->getDescriptorPool();
            allocate_info.descriptorSetCount = 1;
            allocate_info.pSetLayouts        = &m_descriptors[_mesh_per_material].layout;

            if (!m_rhi->allocateDescriptorSets(allocate_info, material._descriptor_set)) {
                LOG_ERROR("refreshMaterialDescriptors: allocation failed");
                continue;
            }

            vk::DescriptorBufferInfo uniform_buffer_info{};
            uniform_buffer_info.buffer = material._uniform_buffer;
            uniform_buffer_info.offset = 0;
            uniform_buffer_info.range  = sizeof(PBRMaterialUniformObject);

            const vk::Sampler sampler =
                material._sampler ? material._sampler
                                  : m_rhi->getOrCreateDefaultSampler(Default_Sampler_Linear);

            const vk::ImageView base_color_view =
                material._base_color_view ? material._base_color_view
                                          : m_global_render_resource->_default_white._image_view;
            const vk::ImageView mr_view =
                material._metallic_roughness_view
                    ? material._metallic_roughness_view
                    : m_global_render_resource->_default_metallic_roughness._image_view;
            const vk::ImageView normal_view =
                material._normal_view ? material._normal_view
                                      : m_global_render_resource->_default_flat_normal._image_view;
            const vk::ImageView occlusion_view =
                material._occlusion_view ? material._occlusion_view
                                         : m_global_render_resource->_default_white._image_view;
            const vk::ImageView emissive_view =
                material._emissive_view ? material._emissive_view
                                        : m_global_render_resource->_default_black._image_view;

            vk::DescriptorImageInfo image_infos[5] = {};
            image_infos[0] = vk::DescriptorImageInfo(sampler, base_color_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);
            image_infos[1] = vk::DescriptorImageInfo(sampler, mr_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);
            image_infos[2] = vk::DescriptorImageInfo(sampler, normal_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);
            image_infos[3] = vk::DescriptorImageInfo(sampler, occlusion_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);
            image_infos[4] = vk::DescriptorImageInfo(sampler, emissive_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);

            std::vector<vk::WriteDescriptorSet> writes;

            vk::WriteDescriptorSet uniform_write{};
            uniform_write.dstSet          = material._descriptor_set;
            uniform_write.dstBinding      = 0;
            uniform_write.descriptorCount = 1;
            uniform_write.descriptorType  = vk::DescriptorType::eUniformBuffer;
            uniform_write.pBufferInfo     = &uniform_buffer_info;
            writes.push_back(uniform_write);

            for (uint32_t i = 0; i < 5; ++i) {
                vk::WriteDescriptorSet image_write{};
                image_write.dstSet          = material._descriptor_set;
                image_write.dstBinding      = 1 + i;
                image_write.descriptorCount = 1;
                image_write.descriptorType  = vk::DescriptorType::eCombinedImageSampler;
                image_write.pImageInfo      = &image_infos[i];
                writes.push_back(image_write);
            }

            m_rhi->updateDescriptorSets(writes);

            LOG_INFO("refreshMaterialDescriptors: material descriptor rebuilt");
        }
    }

    // =========================================================================
    // attachments
    // =========================================================================
    void MainCameraPass::setupAttachments() {
        const auto& swapchain_info = m_rhi->getSwapchainInfo();
        const size_t image_count   = swapchain_info.image_views.size();

        // m_framebuffer.attachments 只作为格式模板, render pass 创建时使用
        m_framebuffer.attachments.resize(_main_camera_pass_custom_attachment_count);
        m_framebuffer.width  = static_cast<int>(swapchain_info.extent.width);
        m_framebuffer.height = static_cast<int>(swapchain_info.extent.height);

        m_framebuffer.attachments[_main_camera_pass_gbuffer_a].format = k_gbuffer_a_format;
        m_framebuffer.attachments[_main_camera_pass_gbuffer_b].format = k_gbuffer_b_format;
        m_framebuffer.attachments[_main_camera_pass_gbuffer_c].format = k_gbuffer_c_format;

        // 每张 swapchain image 一套 G-Buffer (3 帧在飞时不能共用)
        m_gbuffer_attachments.assign(image_count * _main_camera_pass_custom_attachment_count,
                                     FramebufferAttachment{});

        for (size_t image_index = 0; image_index < image_count; ++image_index) {
            for (int buffer_index = 0; buffer_index < _main_camera_pass_custom_attachment_count;
                 ++buffer_index) {
                const vk::Format format = m_framebuffer.attachments[buffer_index].format;

                FramebufferAttachment& attachment =
                    m_gbuffer_attachments[image_index * _main_camera_pass_custom_attachment_count +
                                          buffer_index];
                attachment.format = format;

                vk::ImageCreateInfo info{};
                info.imageType     = vk::ImageType::e2D;
                info.extent.width  = swapchain_info.extent.width;
                info.extent.height = swapchain_info.extent.height;
                info.extent.depth  = 1;
                info.mipLevels     = 1;
                info.arrayLayers   = 1;
                info.format        = format;
                info.tiling        = vk::ImageTiling::eOptimal;
                info.initialLayout = vk::ImageLayout::eUndefined;
                info.usage = vk::ImageUsageFlagBits::eColorAttachment |
                             vk::ImageUsageFlagBits::eInputAttachment;
                info.sharingMode = vk::SharingMode::eExclusive;
                info.samples     = vk::SampleCountFlagBits::e1;

                if (!m_rhi->createImageVMA(info, VMA_MEMORY_USAGE_GPU_ONLY, attachment.image,
                                           attachment.allocation)) {
                    LOG_ERROR("failed to create g-buffer attachment {} of image {}", buffer_index,
                              image_index);
                    continue;
                }

                vk::ImageViewCreateInfo view_info{};
                view_info.viewType                        = vk::ImageViewType::e2D;
                view_info.image                           = attachment.image;
                view_info.format                          = format;
                view_info.subresourceRange.aspectMask     = vk::ImageAspectFlagBits::eColor;
                view_info.subresourceRange.baseMipLevel   = 0;
                view_info.subresourceRange.levelCount     = 1;
                view_info.subresourceRange.baseArrayLayer = 0;
                view_info.subresourceRange.layerCount     = 1;

                attachment.view = m_rhi->createImageView(view_info);
            }
        }

        LOG_INFO("g-buffer attachments created: {}x{}, frames={}", m_framebuffer.width,
                 m_framebuffer.height, image_count);
    }

    // =========================================================================
    // render pass
    // =========================================================================
    void MainCameraPass::setupRenderPass() {
        LOG_INFO("setupRenderPass begin");

        vk::AttachmentDescription attachments[_main_camera_pass_attachment_count] = {};

        // ---------------------------------------------------------------
        // g-buffer a: world normal (rgb) + ambient occlusion (a)
        // ---------------------------------------------------------------
        vk::AttachmentDescription &gbuffer_normal = attachments[_main_camera_pass_gbuffer_a];
        gbuffer_normal.format         = m_framebuffer.attachments[_main_camera_pass_gbuffer_a].format;
        gbuffer_normal.samples        = vk::SampleCountFlagBits::e1;
        gbuffer_normal.loadOp         = vk::AttachmentLoadOp::eClear;
        gbuffer_normal.storeOp        = vk::AttachmentStoreOp::eStore;
        gbuffer_normal.stencilLoadOp  = vk::AttachmentLoadOp::eDontCare;
        gbuffer_normal.stencilStoreOp = vk::AttachmentStoreOp::eDontCare;
        gbuffer_normal.initialLayout  = vk::ImageLayout::eUndefined;
        gbuffer_normal.finalLayout    = vk::ImageLayout::eShaderReadOnlyOptimal;

        // ---------------------------------------------------------------
        // g-buffer b: metallic (r) roughness (g) specular (b) shading model (a)
        // ---------------------------------------------------------------
        vk::AttachmentDescription &gbuffer_metallic_roughness = attachments[_main_camera_pass_gbuffer_b];
        gbuffer_metallic_roughness.format =
            m_framebuffer.attachments[_main_camera_pass_gbuffer_b].format;
        gbuffer_metallic_roughness.samples        = vk::SampleCountFlagBits::e1;
        gbuffer_metallic_roughness.loadOp         = vk::AttachmentLoadOp::eClear;
        gbuffer_metallic_roughness.storeOp        = vk::AttachmentStoreOp::eStore;
        gbuffer_metallic_roughness.stencilLoadOp  = vk::AttachmentLoadOp::eDontCare;
        gbuffer_metallic_roughness.stencilStoreOp = vk::AttachmentStoreOp::eDontCare;
        gbuffer_metallic_roughness.initialLayout  = vk::ImageLayout::eUndefined;
        gbuffer_metallic_roughness.finalLayout    = vk::ImageLayout::eShaderReadOnlyOptimal;

        // ---------------------------------------------------------------
        // g-buffer c: albedo
        // ---------------------------------------------------------------
        vk::AttachmentDescription &gbuffer_albedo = attachments[_main_camera_pass_gbuffer_c];
        gbuffer_albedo.format         = m_framebuffer.attachments[_main_camera_pass_gbuffer_c].format;
        gbuffer_albedo.samples        = vk::SampleCountFlagBits::e1;
        gbuffer_albedo.loadOp         = vk::AttachmentLoadOp::eClear;
        gbuffer_albedo.storeOp        = vk::AttachmentStoreOp::eStore;
        gbuffer_albedo.stencilLoadOp  = vk::AttachmentLoadOp::eDontCare;
        gbuffer_albedo.stencilStoreOp = vk::AttachmentStoreOp::eDontCare;
        gbuffer_albedo.initialLayout  = vk::ImageLayout::eUndefined;
        gbuffer_albedo.finalLayout    = vk::ImageLayout::eShaderReadOnlyOptimal;

        // ---------------------------------------------------------------
        // depth: 由 RHI 统一创建, 所有 pass 共用
        // ---------------------------------------------------------------
        vk::AttachmentDescription &depth = attachments[_main_camera_pass_depth];
        depth.format         = m_rhi->getDepthImageInfo(0).depth_format;
        depth.samples        = vk::SampleCountFlagBits::e1;
        depth.loadOp         = vk::AttachmentLoadOp::eClear;
        depth.storeOp        = vk::AttachmentStoreOp::eStore;
        depth.stencilLoadOp  = vk::AttachmentLoadOp::eDontCare;
        depth.stencilStoreOp = vk::AttachmentStoreOp::eDontCare;
        depth.initialLayout  = vk::ImageLayout::eUndefined;
        // deferred lighting 子通道需要把 depth 作为 input attachment 读取
        depth.finalLayout    = vk::ImageLayout::eShaderReadOnlyOptimal;

        // ---------------------------------------------------------------
        // swapchain image
        // ---------------------------------------------------------------
        vk::AttachmentDescription &swapchain_image = attachments[_main_camera_pass_swap_chain_image];
        swapchain_image.format         = m_rhi->getSwapchainInfo().image_format;
        swapchain_image.samples        = vk::SampleCountFlagBits::e1;
        swapchain_image.loadOp         = vk::AttachmentLoadOp::eClear;
        swapchain_image.storeOp        = vk::AttachmentStoreOp::eStore;
        swapchain_image.stencilLoadOp  = vk::AttachmentLoadOp::eDontCare;
        swapchain_image.stencilStoreOp = vk::AttachmentStoreOp::eDontCare;
        swapchain_image.initialLayout  = vk::ImageLayout::eUndefined;
        // UI pass 会在这个 pass 之后以 Load 方式叠加 ImGui 并最终转换到 PresentSrcKHR
        swapchain_image.finalLayout    = vk::ImageLayout::eColorAttachmentOptimal;

        // ---------------------------------------------------------------
        // subpass 0: g-buffer
        // ---------------------------------------------------------------
        vk::AttachmentReference gbuffer_color_references[3] = {};
        gbuffer_color_references[0].attachment = _main_camera_pass_gbuffer_a;
        gbuffer_color_references[0].layout     = vk::ImageLayout::eColorAttachmentOptimal;
        gbuffer_color_references[1].attachment = _main_camera_pass_gbuffer_b;
        gbuffer_color_references[1].layout     = vk::ImageLayout::eColorAttachmentOptimal;
        gbuffer_color_references[2].attachment = _main_camera_pass_gbuffer_c;
        gbuffer_color_references[2].layout     = vk::ImageLayout::eColorAttachmentOptimal;

        vk::AttachmentReference gbuffer_depth_reference{};
        gbuffer_depth_reference.attachment = _main_camera_pass_depth;
        gbuffer_depth_reference.layout     = vk::ImageLayout::eDepthStencilAttachmentOptimal;

        vk::SubpassDescription subpasses[_main_camera_subpass_count] = {};

        vk::SubpassDescription &gbuffer_subpass = subpasses[_main_camera_subpass_gbuffer];
        gbuffer_subpass.pipelineBindPoint       = vk::PipelineBindPoint::eGraphics;
        gbuffer_subpass.colorAttachmentCount    = 3;
        gbuffer_subpass.pColorAttachments       = gbuffer_color_references;
        gbuffer_subpass.pDepthStencilAttachment = &gbuffer_depth_reference;

        // ---------------------------------------------------------------
        // subpass 1: deferred lighting (读取 g-buffer, 写 swapchain image)
        // ---------------------------------------------------------------
        vk::AttachmentReference lighting_input_references[4] = {};
        lighting_input_references[0].attachment = _main_camera_pass_gbuffer_a;
        lighting_input_references[0].layout     = vk::ImageLayout::eShaderReadOnlyOptimal;
        lighting_input_references[1].attachment = _main_camera_pass_gbuffer_b;
        lighting_input_references[1].layout     = vk::ImageLayout::eShaderReadOnlyOptimal;
        lighting_input_references[2].attachment = _main_camera_pass_gbuffer_c;
        lighting_input_references[2].layout     = vk::ImageLayout::eShaderReadOnlyOptimal;
        lighting_input_references[3].attachment = _main_camera_pass_depth;
        lighting_input_references[3].layout     = vk::ImageLayout::eShaderReadOnlyOptimal;

        vk::AttachmentReference lighting_color_reference{};
        lighting_color_reference.attachment = _main_camera_pass_swap_chain_image;
        lighting_color_reference.layout     = vk::ImageLayout::eColorAttachmentOptimal;

        vk::SubpassDescription &lighting_subpass = subpasses[_main_camera_subpass_deferred_lighting];
        lighting_subpass.pipelineBindPoint       = vk::PipelineBindPoint::eGraphics;
        lighting_subpass.inputAttachmentCount    = 4;
        lighting_subpass.pInputAttachments       = lighting_input_references;
        lighting_subpass.colorAttachmentCount    = 1;
        lighting_subpass.pColorAttachments       = &lighting_color_reference;
        lighting_subpass.pDepthStencilAttachment = nullptr;

        // ---------------------------------------------------------------
        // subpass 2: forward lighting (透明材质)
        //
        // 延迟渲染无法保存半透明表面, BLEND 材质由这个 subpass 前向渲染:
        //   - 写入同一张 swapchain image, 以 loadOp = Load 叠加混合
        //   - 复用深度附件做深度测试 (不写入), 让透明物体被不透明物体遮挡
        // ---------------------------------------------------------------
        vk::AttachmentReference forward_color_reference{};
        forward_color_reference.attachment = _main_camera_pass_swap_chain_image;
        forward_color_reference.layout     = vk::ImageLayout::eColorAttachmentOptimal;

        vk::AttachmentReference forward_depth_reference{};
        forward_depth_reference.attachment = _main_camera_pass_depth;
        forward_depth_reference.layout     = vk::ImageLayout::eDepthStencilAttachmentOptimal;

        vk::SubpassDescription &forward_subpass = subpasses[_main_camera_subpass_forward_lighting];
        forward_subpass.pipelineBindPoint       = vk::PipelineBindPoint::eGraphics;
        forward_subpass.colorAttachmentCount    = 1;
        forward_subpass.pColorAttachments       = &forward_color_reference;
        forward_subpass.pDepthStencilAttachment = &forward_depth_reference;

        // ---------------------------------------------------------------
        // subpass dependencies
        // ---------------------------------------------------------------
        vk::SubpassDependency dependencies[4] = {};

        // external -> g-buffer
        vk::SubpassDependency &external_to_gbuffer = dependencies[0];
        external_to_gbuffer.srcSubpass    = VK_SUBPASS_EXTERNAL;
        external_to_gbuffer.dstSubpass    = _main_camera_subpass_gbuffer;
        external_to_gbuffer.srcStageMask  = vk::PipelineStageFlagBits::eTopOfPipe;
        external_to_gbuffer.dstStageMask  = vk::PipelineStageFlagBits::eColorAttachmentOutput |
                                            vk::PipelineStageFlagBits::eEarlyFragmentTests |
                                            vk::PipelineStageFlagBits::eLateFragmentTests;
        external_to_gbuffer.srcAccessMask = {};
        external_to_gbuffer.dstAccessMask = vk::AccessFlagBits::eColorAttachmentWrite |
                                            vk::AccessFlagBits::eDepthStencilAttachmentWrite;
        external_to_gbuffer.dependencyFlags = vk::DependencyFlagBits::eByRegion;

        // g-buffer -> deferred lighting
        // deferred lighting 会同时读取颜色附件和深度附件, 因此源阶段/访问必须覆盖
        // 颜色写入和深度写入
        vk::SubpassDependency &gbuffer_to_lighting = dependencies[1];
        gbuffer_to_lighting.srcSubpass    = _main_camera_subpass_gbuffer;
        gbuffer_to_lighting.dstSubpass    = _main_camera_subpass_deferred_lighting;
        gbuffer_to_lighting.srcStageMask  = vk::PipelineStageFlagBits::eColorAttachmentOutput |
                                            vk::PipelineStageFlagBits::eEarlyFragmentTests |
                                            vk::PipelineStageFlagBits::eLateFragmentTests;
        gbuffer_to_lighting.dstStageMask  = vk::PipelineStageFlagBits::eFragmentShader;
        gbuffer_to_lighting.srcAccessMask = vk::AccessFlagBits::eColorAttachmentWrite |
                                            vk::AccessFlagBits::eDepthStencilAttachmentWrite;
        gbuffer_to_lighting.dstAccessMask = vk::AccessFlagBits::eInputAttachmentRead;
        gbuffer_to_lighting.dependencyFlags = vk::DependencyFlagBits::eByRegion;

        // deferred lighting -> forward lighting (透明材质叠加)
        // 1. 颜色: subpass 1 写了 swapchain image, subpass 2 要混合到同一张图上
        // 2. 深度: subpass 1 以 input attachment 读, subpass 2 以深度附件读
        //    两者布局不同 (ShaderReadOnly -> DepthStencilAttachment), 由 render pass
        //    自动插入布局转换, 这里显式声明依赖保证可见性
        vk::SubpassDependency &lighting_to_forward = dependencies[2];
        lighting_to_forward.srcSubpass    = _main_camera_subpass_deferred_lighting;
        lighting_to_forward.dstSubpass    = _main_camera_subpass_forward_lighting;
        lighting_to_forward.srcStageMask  = vk::PipelineStageFlagBits::eColorAttachmentOutput;
        lighting_to_forward.dstStageMask  = vk::PipelineStageFlagBits::eColorAttachmentOutput |
                                            vk::PipelineStageFlagBits::eEarlyFragmentTests |
                                            vk::PipelineStageFlagBits::eLateFragmentTests;
        lighting_to_forward.srcAccessMask = vk::AccessFlagBits::eColorAttachmentWrite;
        lighting_to_forward.dstAccessMask = vk::AccessFlagBits::eColorAttachmentRead |
                                            vk::AccessFlagBits::eColorAttachmentWrite |
                                            vk::AccessFlagBits::eDepthStencilAttachmentRead;
        lighting_to_forward.dependencyFlags = vk::DependencyFlagBits::eByRegion;

        // forward lighting -> external (UI pass 会继续读写这张 swapchain image)
        vk::SubpassDependency &lighting_to_external = dependencies[3];
        lighting_to_external.srcSubpass    = _main_camera_subpass_forward_lighting;
        lighting_to_external.dstSubpass    = VK_SUBPASS_EXTERNAL;
        lighting_to_external.srcStageMask  = vk::PipelineStageFlagBits::eColorAttachmentOutput;
        lighting_to_external.dstStageMask  = vk::PipelineStageFlagBits::eColorAttachmentOutput;
        lighting_to_external.srcAccessMask = vk::AccessFlagBits::eColorAttachmentWrite;
        lighting_to_external.dstAccessMask = vk::AccessFlagBits::eColorAttachmentRead |
                                             vk::AccessFlagBits::eColorAttachmentWrite;
        lighting_to_external.dependencyFlags = vk::DependencyFlagBits::eByRegion;

        vk::RenderPassCreateInfo render_pass_info{};
        render_pass_info.attachmentCount = _main_camera_pass_attachment_count;
        render_pass_info.pAttachments    = attachments;
        render_pass_info.subpassCount    = _main_camera_subpass_count;
        render_pass_info.pSubpasses      = subpasses;
        render_pass_info.dependencyCount = 4;
        render_pass_info.pDependencies   = dependencies;

        if (!m_rhi->createRenderPass(render_pass_info, m_framebuffer.render_pass)) {
            LOG_ERROR("failed to create main camera render pass");
        }

        LOG_INFO("setupRenderPass end");
    }

    // =========================================================================
    // descriptor set layouts
    // =========================================================================
    void MainCameraPass::setupDescriptorSetLayout() {
        LOG_INFO("setupDescriptorSetLayout start");
        m_descriptors.resize(_layout_type_count);

        // ---------------------------------------------------------------
        // set = 0: per frame + per draw call storage buffer (dynamic)
        // ---------------------------------------------------------------
        {
            vk::DescriptorSetLayoutBinding mesh_global_layout_bindings[2] = {};

            mesh_global_layout_bindings[0].binding         = 0;
            mesh_global_layout_bindings[0].descriptorType  = vk::DescriptorType::eStorageBufferDynamic;
            mesh_global_layout_bindings[0].descriptorCount = 1;
            mesh_global_layout_bindings[0].stageFlags =
                vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment;

            mesh_global_layout_bindings[1].binding         = 1;
            mesh_global_layout_bindings[1].descriptorType  = vk::DescriptorType::eStorageBufferDynamic;
            mesh_global_layout_bindings[1].descriptorCount = 1;
            mesh_global_layout_bindings[1].stageFlags =
                vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment;

            vk::DescriptorSetLayoutCreateInfo create_info{};
            create_info.bindingCount = 2;
            create_info.pBindings    = mesh_global_layout_bindings;

            m_rhi->createDescriptorSetLayout(create_info, m_descriptors[_mesh_global].layout);
        }

        // ---------------------------------------------------------------
        // set = 1: per material (uniform buffer + 5 textures)
        // ---------------------------------------------------------------
        {
            vk::DescriptorSetLayoutBinding material_layout_bindings[6] = {};

            material_layout_bindings[0].binding         = 0;
            material_layout_bindings[0].descriptorType  = vk::DescriptorType::eUniformBuffer;
            material_layout_bindings[0].descriptorCount = 1;
            material_layout_bindings[0].stageFlags      = vk::ShaderStageFlagBits::eFragment;

            for (uint32_t binding = 1; binding < 6; ++binding) {
                material_layout_bindings[binding].binding         = binding;
                material_layout_bindings[binding].descriptorType  = vk::DescriptorType::eCombinedImageSampler;
                material_layout_bindings[binding].descriptorCount = 1;
                material_layout_bindings[binding].stageFlags      = vk::ShaderStageFlagBits::eFragment;
            }

            vk::DescriptorSetLayoutCreateInfo create_info{};
            create_info.bindingCount = 6;
            create_info.pBindings    = material_layout_bindings;

            m_rhi->createDescriptorSetLayout(create_info, m_descriptors[_mesh_per_material].layout);
        }

        // ---------------------------------------------------------------
        // set = 0 of the deferred lighting pipeline:
        //   4 input attachments + per frame storage buffer + 环境贴图 + 阴影贴图
        // ---------------------------------------------------------------
        {
            vk::DescriptorSetLayoutBinding lighting_layout_bindings[7] = {};

            for (uint32_t binding = 0; binding < 4; ++binding) {
                lighting_layout_bindings[binding].binding         = binding;
                lighting_layout_bindings[binding].descriptorType  = vk::DescriptorType::eInputAttachment;
                lighting_layout_bindings[binding].descriptorCount = 1;
                lighting_layout_bindings[binding].stageFlags      = vk::ShaderStageFlagBits::eFragment;
            }

            lighting_layout_bindings[4].binding         = 4;
            lighting_layout_bindings[4].descriptorType  = vk::DescriptorType::eStorageBufferDynamic;
            lighting_layout_bindings[4].descriptorCount = 1;
            lighting_layout_bindings[4].stageFlags      = vk::ShaderStageFlagBits::eFragment;

            // binding 5: 环境贴图 (equirectangular HDR)
            lighting_layout_bindings[5].binding         = 5;
            lighting_layout_bindings[5].descriptorType  = vk::DescriptorType::eCombinedImageSampler;
            lighting_layout_bindings[5].descriptorCount = 1;
            lighting_layout_bindings[5].stageFlags      = vk::ShaderStageFlagBits::eFragment;

            // binding 6: 方向光阴影贴图 (depth)
            lighting_layout_bindings[6].binding         = 6;
            lighting_layout_bindings[6].descriptorType  = vk::DescriptorType::eCombinedImageSampler;
            lighting_layout_bindings[6].descriptorCount = 1;
            lighting_layout_bindings[6].stageFlags      = vk::ShaderStageFlagBits::eFragment;

            vk::DescriptorSetLayoutCreateInfo create_info{};
            create_info.bindingCount = 7;
            create_info.pBindings    = lighting_layout_bindings;

            m_rhi->createDescriptorSetLayout(create_info, m_descriptors[_deferred_lighting].layout);
        }

        LOG_INFO("setupDescriptorSetLayout end");
    }

    // =========================================================================
    // graphics pipelines
    // =========================================================================
    void MainCameraPass::setupPipeline() {
        LOG_INFO("setupPipeline start");
        m_render_pipelines.resize(_render_pipeline_type_count);

        const vk::Viewport viewport = m_rhi->getSwapchainInfo().viewport;
        const vk::Rect2D   scissor  = m_rhi->getSwapchainInfo().scissor;

        // ---------------------------------------------------------------------
        // g-buffer pipeline
        // ---------------------------------------------------------------------
        {
            vk::DescriptorSetLayout descriptor_set_layouts[2] = {
                m_descriptors[_mesh_global].layout,
                m_descriptors[_mesh_per_material].layout};

            vk::PipelineLayoutCreateInfo pipeline_layout_create_info{};
            pipeline_layout_create_info.setLayoutCount = 2;
            pipeline_layout_create_info.pSetLayouts    = descriptor_set_layouts;

            m_rhi->createPipelineLayout(pipeline_layout_create_info,
                                        m_render_pipelines[_render_pipeline_type_mesh_gbuffer].layout);

            auto vertex_code   = VulkanUtil::readSPVFile("shaders/mesh_vert.spv");
            auto fragment_code = VulkanUtil::readSPVFile("shaders/mesh_gbuffer_frag.spv");

            vk::ShaderModule shader_module_vertex   = m_rhi->createShaderModule(vertex_code);
            vk::ShaderModule shader_module_fragment = m_rhi->createShaderModule(fragment_code);

            vk::PipelineShaderStageCreateInfo shader_stages[2] = {};
            shader_stages[0].stage  = vk::ShaderStageFlagBits::eVertex;
            shader_stages[0].pName  = "main";
            shader_stages[0].module = shader_module_vertex;
            shader_stages[1].stage  = vk::ShaderStageFlagBits::eFragment;
            shader_stages[1].pName  = "main";
            shader_stages[1].module = shader_module_fragment;

            auto vertex_binding_descriptions    = MeshVertex::getBindingDescriptions();
            auto vertex_attribute_descriptions  = MeshVertex::getAttributeDescriptions();

            vk::PipelineVertexInputStateCreateInfo vertex_input_create_info{};
            vertex_input_create_info.vertexBindingDescriptionCount =
                static_cast<uint32_t>(vertex_binding_descriptions.size());
            vertex_input_create_info.pVertexBindingDescriptions = vertex_binding_descriptions.data();
            vertex_input_create_info.vertexAttributeDescriptionCount =
                static_cast<uint32_t>(vertex_attribute_descriptions.size());
            vertex_input_create_info.pVertexAttributeDescriptions = vertex_attribute_descriptions.data();

            vk::PipelineInputAssemblyStateCreateInfo input_assembly_create_info{};
            input_assembly_create_info.topology               = vk::PrimitiveTopology::eTriangleList;
            input_assembly_create_info.primitiveRestartEnable = vk::False;

            vk::PipelineViewportStateCreateInfo viewport_state_create_info{};
            viewport_state_create_info.viewportCount = 1;
            viewport_state_create_info.pViewports    = &viewport;
            viewport_state_create_info.scissorCount  = 1;
            viewport_state_create_info.pScissors     = &scissor;

            vk::PipelineRasterizationStateCreateInfo rasterization_state_create_info{};
            rasterization_state_create_info.depthClampEnable        = vk::False;
            rasterization_state_create_info.rasterizerDiscardEnable = vk::False;
            rasterization_state_create_info.polygonMode             = vk::PolygonMode::eFill;
            rasterization_state_create_info.lineWidth               = 1.0f;
            rasterization_state_create_info.cullMode                = vk::CullModeFlagBits::eNone;
            rasterization_state_create_info.frontFace               = vk::FrontFace::eCounterClockwise;
            rasterization_state_create_info.depthBiasEnable         = vk::False;

            vk::PipelineMultisampleStateCreateInfo multisample_state_create_info{};
            multisample_state_create_info.sampleShadingEnable  = vk::False;
            multisample_state_create_info.rasterizationSamples = vk::SampleCountFlagBits::e1;

            vk::PipelineColorBlendAttachmentState color_blend_attachments[3] = {};
            for (int i = 0; i < 3; ++i) {
                color_blend_attachments[i].colorWriteMask =
                    vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
                    vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA;
                color_blend_attachments[i].blendEnable = vk::False;
            }

            vk::PipelineColorBlendStateCreateInfo color_blend_state_create_info{};
            color_blend_state_create_info.logicOpEnable = vk::False;
            color_blend_state_create_info.logicOp       = vk::LogicOp::eCopy;
            color_blend_state_create_info.attachmentCount = 3;
            color_blend_state_create_info.pAttachments    = color_blend_attachments;

            vk::PipelineDepthStencilStateCreateInfo depth_stencil_create_info{};
            depth_stencil_create_info.depthTestEnable  = vk::True;
            depth_stencil_create_info.depthWriteEnable = vk::True;
            depth_stencil_create_info.depthCompareOp   = vk::CompareOp::eLess;
            depth_stencil_create_info.depthBoundsTestEnable = vk::False;
            depth_stencil_create_info.stencilTestEnable     = vk::False;

            std::array<vk::DynamicState, 2> dynamic_states{vk::DynamicState::eViewport,
                                                           vk::DynamicState::eScissor};
            vk::PipelineDynamicStateCreateInfo dynamic_state_create_info{};
            dynamic_state_create_info.dynamicStateCount = static_cast<uint32_t>(dynamic_states.size());
            dynamic_state_create_info.pDynamicStates    = dynamic_states.data();

            vk::GraphicsPipelineCreateInfo graphics_pipeline_create_info{};
            graphics_pipeline_create_info.stageCount          = 2;
            graphics_pipeline_create_info.pStages             = shader_stages;
            graphics_pipeline_create_info.pVertexInputState   = &vertex_input_create_info;
            graphics_pipeline_create_info.pInputAssemblyState = &input_assembly_create_info;
            graphics_pipeline_create_info.pViewportState      = &viewport_state_create_info;
            graphics_pipeline_create_info.pRasterizationState = &rasterization_state_create_info;
            graphics_pipeline_create_info.pMultisampleState   = &multisample_state_create_info;
            graphics_pipeline_create_info.pColorBlendState    = &color_blend_state_create_info;
            graphics_pipeline_create_info.pDepthStencilState  = &depth_stencil_create_info;
            graphics_pipeline_create_info.pDynamicState       = &dynamic_state_create_info;
            graphics_pipeline_create_info.layout              = m_render_pipelines[_render_pipeline_type_mesh_gbuffer].layout;
            graphics_pipeline_create_info.renderPass          = m_framebuffer.render_pass;
            graphics_pipeline_create_info.subpass             = _main_camera_subpass_gbuffer;

            if (!m_rhi->createGraphicsPipeline(
                    graphics_pipeline_create_info,
                    m_render_pipelines[_render_pipeline_type_mesh_gbuffer].pipeline)) {
                LOG_ERROR("failed to create g-buffer pipeline");
            }

            // shader module 仅在创建 pipeline 时使用, 建完即可销毁
            m_rhi->destroyShaderModule(shader_module_vertex);
            m_rhi->destroyShaderModule(shader_module_fragment);

            LOG_INFO("create gbuffer pipeline end");
        }

        // ---------------------------------------------------------------------
        // deferred lighting pipeline (fullscreen triangle)
        // ---------------------------------------------------------------------
        {
            vk::DescriptorSetLayout descriptor_set_layouts[1] = {
                m_descriptors[_deferred_lighting].layout};

            vk::PipelineLayoutCreateInfo pipeline_layout_create_info{};
            pipeline_layout_create_info.setLayoutCount = 1;
            pipeline_layout_create_info.pSetLayouts    = descriptor_set_layouts;

            m_rhi->createPipelineLayout(pipeline_layout_create_info,
                                        m_render_pipelines[_render_pipeline_type_deferred_lighting].layout);

            auto vertex_code   = VulkanUtil::readSPVFile("shaders/deferred_lighting_vert.spv");
            auto fragment_code = VulkanUtil::readSPVFile("shaders/deferred_lighting_frag.spv");

            vk::ShaderModule shader_module_vertex   = m_rhi->createShaderModule(vertex_code);
            vk::ShaderModule shader_module_fragment = m_rhi->createShaderModule(fragment_code);

            vk::PipelineShaderStageCreateInfo shader_stages[2] = {};
            shader_stages[0].stage  = vk::ShaderStageFlagBits::eVertex;
            shader_stages[0].pName  = "main";
            shader_stages[0].module = shader_module_vertex;
            shader_stages[1].stage  = vk::ShaderStageFlagBits::eFragment;
            shader_stages[1].pName  = "main";
            shader_stages[1].module = shader_module_fragment;

            vk::PipelineVertexInputStateCreateInfo vertex_input_create_info{};

            vk::PipelineInputAssemblyStateCreateInfo input_assembly_create_info{};
            input_assembly_create_info.topology               = vk::PrimitiveTopology::eTriangleList;
            input_assembly_create_info.primitiveRestartEnable = vk::False;

            vk::PipelineViewportStateCreateInfo viewport_state_create_info{};
            viewport_state_create_info.viewportCount = 1;
            viewport_state_create_info.pViewports    = &viewport;
            viewport_state_create_info.scissorCount  = 1;
            viewport_state_create_info.pScissors     = &scissor;

            vk::PipelineRasterizationStateCreateInfo rasterization_state_create_info{};
            rasterization_state_create_info.depthClampEnable        = vk::False;
            rasterization_state_create_info.rasterizerDiscardEnable = vk::False;
            rasterization_state_create_info.polygonMode             = vk::PolygonMode::eFill;
            rasterization_state_create_info.lineWidth               = 1.0f;
            rasterization_state_create_info.cullMode                = vk::CullModeFlagBits::eNone;
            rasterization_state_create_info.frontFace               = vk::FrontFace::eCounterClockwise;
            rasterization_state_create_info.depthBiasEnable         = vk::False;

            vk::PipelineMultisampleStateCreateInfo multisample_state_create_info{};
            multisample_state_create_info.sampleShadingEnable  = vk::False;
            multisample_state_create_info.rasterizationSamples = vk::SampleCountFlagBits::e1;

            vk::PipelineColorBlendAttachmentState color_blend_attachment{};
            color_blend_attachment.colorWriteMask =
                vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
                vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA;
            color_blend_attachment.blendEnable = vk::False;

            vk::PipelineColorBlendStateCreateInfo color_blend_state_create_info{};
            color_blend_state_create_info.logicOpEnable   = vk::False;
            color_blend_state_create_info.logicOp         = vk::LogicOp::eCopy;
            color_blend_state_create_info.attachmentCount = 1;
            color_blend_state_create_info.pAttachments    = &color_blend_attachment;

            // 这个子通道没有深度附件, 必须关闭深度测试
            vk::PipelineDepthStencilStateCreateInfo depth_stencil_create_info{};
            depth_stencil_create_info.depthTestEnable       = vk::False;
            depth_stencil_create_info.depthWriteEnable      = vk::False;
            depth_stencil_create_info.depthCompareOp        = vk::CompareOp::eAlways;
            depth_stencil_create_info.depthBoundsTestEnable = vk::False;
            depth_stencil_create_info.stencilTestEnable     = vk::False;

            std::array<vk::DynamicState, 2> dynamic_states{vk::DynamicState::eViewport,
                                                           vk::DynamicState::eScissor};
            vk::PipelineDynamicStateCreateInfo dynamic_state_create_info{};
            dynamic_state_create_info.dynamicStateCount = static_cast<uint32_t>(dynamic_states.size());
            dynamic_state_create_info.pDynamicStates    = dynamic_states.data();

            vk::GraphicsPipelineCreateInfo graphics_pipeline_create_info{};
            graphics_pipeline_create_info.stageCount          = 2;
            graphics_pipeline_create_info.pStages             = shader_stages;
            graphics_pipeline_create_info.pVertexInputState   = &vertex_input_create_info;
            graphics_pipeline_create_info.pInputAssemblyState = &input_assembly_create_info;
            graphics_pipeline_create_info.pViewportState      = &viewport_state_create_info;
            graphics_pipeline_create_info.pRasterizationState = &rasterization_state_create_info;
            graphics_pipeline_create_info.pMultisampleState   = &multisample_state_create_info;
            graphics_pipeline_create_info.pColorBlendState    = &color_blend_state_create_info;
            graphics_pipeline_create_info.pDepthStencilState  = &depth_stencil_create_info;
            graphics_pipeline_create_info.pDynamicState       = &dynamic_state_create_info;
            graphics_pipeline_create_info.layout =
                m_render_pipelines[_render_pipeline_type_deferred_lighting].layout;
            graphics_pipeline_create_info.renderPass = m_framebuffer.render_pass;
            graphics_pipeline_create_info.subpass    = _main_camera_subpass_deferred_lighting;

            if (!m_rhi->createGraphicsPipeline(
                    graphics_pipeline_create_info,
                    m_render_pipelines[_render_pipeline_type_deferred_lighting].pipeline)) {
                LOG_ERROR("failed to create deferred lighting pipeline");
            }

            // shader module 仅在创建 pipeline 时使用, 建完即可销毁
            m_rhi->destroyShaderModule(shader_module_vertex);
            m_rhi->destroyShaderModule(shader_module_fragment);

            LOG_INFO("create deferred lighting pipeline end");
        }

        // ---------------------------------------------------------------------
        // forward lighting pipeline (透明材质)
        //
        // 复用 g-buffer 的 descriptor set layout (set 0 = 全局数据, set 1 = 材质),
        // 顶点布局与 mesh.vert 相同, 区别在于:
        //   - 打开 alpha 混合 (src_alpha, 1 - src_alpha)
        //   - 深度测试开启但禁止写入, 避免透明物体破坏深度
        //   - 关闭背面剔除, 玻璃等双面材质需要看到背面
        // ---------------------------------------------------------------------
        {
            vk::DescriptorSetLayout descriptor_set_layouts[2] = {
                m_descriptors[_mesh_global].layout,
                m_descriptors[_mesh_per_material].layout};

            vk::PipelineLayoutCreateInfo pipeline_layout_create_info{};
            pipeline_layout_create_info.setLayoutCount = 2;
            pipeline_layout_create_info.pSetLayouts    = descriptor_set_layouts;

            m_rhi->createPipelineLayout(
                pipeline_layout_create_info,
                m_render_pipelines[_render_pipeline_type_forward_lighting].layout);

            auto vertex_code   = VulkanUtil::readSPVFile("shaders/mesh_vert.spv");
            auto fragment_code = VulkanUtil::readSPVFile("shaders/forward_lighting_frag.spv");

            vk::ShaderModule shader_module_vertex   = m_rhi->createShaderModule(vertex_code);
            vk::ShaderModule shader_module_fragment = m_rhi->createShaderModule(fragment_code);

            vk::PipelineShaderStageCreateInfo shader_stages[2] = {};
            shader_stages[0].stage  = vk::ShaderStageFlagBits::eVertex;
            shader_stages[0].pName  = "main";
            shader_stages[0].module = shader_module_vertex;
            shader_stages[1].stage  = vk::ShaderStageFlagBits::eFragment;
            shader_stages[1].pName  = "main";
            shader_stages[1].module = shader_module_fragment;

            auto vertex_binding_descriptions   = MeshVertex::getBindingDescriptions();
            auto vertex_attribute_descriptions = MeshVertex::getAttributeDescriptions();

            vk::PipelineVertexInputStateCreateInfo vertex_input_create_info{};
            vertex_input_create_info.vertexBindingDescriptionCount =
                static_cast<uint32_t>(vertex_binding_descriptions.size());
            vertex_input_create_info.pVertexBindingDescriptions = vertex_binding_descriptions.data();
            vertex_input_create_info.vertexAttributeDescriptionCount =
                static_cast<uint32_t>(vertex_attribute_descriptions.size());
            vertex_input_create_info.pVertexAttributeDescriptions =
                vertex_attribute_descriptions.data();

            vk::PipelineInputAssemblyStateCreateInfo input_assembly_create_info{};
            input_assembly_create_info.topology               = vk::PrimitiveTopology::eTriangleList;
            input_assembly_create_info.primitiveRestartEnable = vk::False;

            vk::PipelineViewportStateCreateInfo viewport_state_create_info{};
            viewport_state_create_info.viewportCount = 1;
            viewport_state_create_info.pViewports    = &viewport;
            viewport_state_create_info.scissorCount  = 1;
            viewport_state_create_info.pScissors     = &scissor;

            vk::PipelineRasterizationStateCreateInfo rasterization_state_create_info{};
            rasterization_state_create_info.depthClampEnable        = vk::False;
            rasterization_state_create_info.rasterizerDiscardEnable = vk::False;
            rasterization_state_create_info.polygonMode             = vk::PolygonMode::eFill;
            rasterization_state_create_info.lineWidth               = 1.0f;
            // 只画正面: 双面透明材质的第 2 遍 (背面由 forward_lighting_back 管线绘制)
            rasterization_state_create_info.cullMode                = vk::CullModeFlagBits::eBack;
            rasterization_state_create_info.frontFace               = vk::FrontFace::eCounterClockwise;
            rasterization_state_create_info.depthBiasEnable         = vk::False;

            vk::PipelineMultisampleStateCreateInfo multisample_state_create_info{};
            multisample_state_create_info.sampleShadingEnable  = vk::False;
            multisample_state_create_info.rasterizationSamples = vk::SampleCountFlagBits::e1;

            vk::PipelineColorBlendAttachmentState color_blend_attachment{};
            color_blend_attachment.colorWriteMask =
                vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
                vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA;
            color_blend_attachment.blendEnable         = vk::True;
            color_blend_attachment.srcColorBlendFactor = vk::BlendFactor::eSrcAlpha;
            color_blend_attachment.dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
            color_blend_attachment.colorBlendOp        = vk::BlendOp::eAdd;
            // 预乘 alpha 的 alpha 通道: dst = src_alpha * 1 + dst * (1 - src_alpha)
            color_blend_attachment.srcAlphaBlendFactor = vk::BlendFactor::eOne;
            color_blend_attachment.dstAlphaBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
            color_blend_attachment.alphaBlendOp        = vk::BlendOp::eAdd;

            vk::PipelineColorBlendStateCreateInfo color_blend_state_create_info{};
            color_blend_state_create_info.logicOpEnable   = vk::False;
            color_blend_state_create_info.logicOp         = vk::LogicOp::eCopy;
            color_blend_state_create_info.attachmentCount = 1;
            color_blend_state_create_info.pAttachments    = &color_blend_attachment;

            // 透明材质参与深度测试 (被不透明物体遮挡), 但不写深度
            //
            // 用 eLessOrEqual:
            //   - 玻璃在 G-Buffer 阶段被跳过, 其覆盖区域的深度仍是 clear 值 1.0,
            //     玻璃自身深度 < 1.0, 所以能通过测试
            //   - 玻璃与钟体重叠处, 钟体深度更大(更远), 玻璃在前, 同样通过
            //   因此透明物体能被不透明物体正确遮挡。
            vk::PipelineDepthStencilStateCreateInfo depth_stencil_create_info{};
            depth_stencil_create_info.depthTestEnable       = vk::True;
            depth_stencil_create_info.depthWriteEnable      = vk::False;
            depth_stencil_create_info.depthCompareOp        = vk::CompareOp::eLessOrEqual;
            depth_stencil_create_info.depthBoundsTestEnable = vk::False;
            depth_stencil_create_info.stencilTestEnable     = vk::False;

            std::array<vk::DynamicState, 2> dynamic_states{vk::DynamicState::eViewport,
                                                           vk::DynamicState::eScissor};
            vk::PipelineDynamicStateCreateInfo dynamic_state_create_info{};
            dynamic_state_create_info.dynamicStateCount = static_cast<uint32_t>(dynamic_states.size());
            dynamic_state_create_info.pDynamicStates    = dynamic_states.data();

            vk::GraphicsPipelineCreateInfo graphics_pipeline_create_info{};
            graphics_pipeline_create_info.stageCount          = 2;
            graphics_pipeline_create_info.pStages             = shader_stages;
            graphics_pipeline_create_info.pVertexInputState   = &vertex_input_create_info;
            graphics_pipeline_create_info.pInputAssemblyState = &input_assembly_create_info;
            graphics_pipeline_create_info.pViewportState      = &viewport_state_create_info;
            graphics_pipeline_create_info.pRasterizationState = &rasterization_state_create_info;
            graphics_pipeline_create_info.pMultisampleState   = &multisample_state_create_info;
            graphics_pipeline_create_info.pColorBlendState    = &color_blend_state_create_info;
            graphics_pipeline_create_info.pDepthStencilState  = &depth_stencil_create_info;
            graphics_pipeline_create_info.pDynamicState       = &dynamic_state_create_info;
            graphics_pipeline_create_info.layout =
                m_render_pipelines[_render_pipeline_type_forward_lighting].layout;
            graphics_pipeline_create_info.renderPass = m_framebuffer.render_pass;
            graphics_pipeline_create_info.subpass    = _main_camera_subpass_forward_lighting;

            if (!m_rhi->createGraphicsPipeline(
                    graphics_pipeline_create_info,
                    m_render_pipelines[_render_pipeline_type_forward_lighting].pipeline)) {
                LOG_ERROR("failed to create forward lighting pipeline");
            }

            // shader module 仅在创建 pipeline 时使用, 建完即可销毁
            m_rhi->destroyShaderModule(shader_module_vertex);
            m_rhi->destroyShaderModule(shader_module_fragment);

            LOG_INFO("create forward lighting pipeline end");
        }

        // ---------------------------------------------------------------------
        // forward lighting pipeline (透明材质, 只画背面)
        //
        // 双面透明材质 (玻璃罩) 需要分两遍绘制才能得到正确的外观:
        //   第 1 遍: 剔除正面, 只画背面  -> 先铺上透过玻璃看到的"内壁"
        //   第 2 遍: 剔除背面, 只画正面  -> 再叠加朝向观察者的外层
        // 如果只用 cullMode = eNone 一遍画完, 正反两层会被同时混合,
        // 表现为物体一转过来就异常透明、看不到厚度 (背面没有剔除的错觉)。
        // ---------------------------------------------------------------------
        {
            vk::DescriptorSetLayout descriptor_set_layouts[2] = {
                m_descriptors[_mesh_global].layout,
                m_descriptors[_mesh_per_material].layout};

            vk::PipelineLayoutCreateInfo pipeline_layout_create_info{};
            pipeline_layout_create_info.setLayoutCount = 2;
            pipeline_layout_create_info.pSetLayouts    = descriptor_set_layouts;

            m_rhi->createPipelineLayout(
                pipeline_layout_create_info,
                m_render_pipelines[_render_pipeline_type_forward_lighting_back].layout);

            auto vertex_code   = VulkanUtil::readSPVFile("shaders/mesh_vert.spv");
            auto fragment_code = VulkanUtil::readSPVFile("shaders/forward_lighting_frag.spv");

            vk::ShaderModule shader_module_vertex   = m_rhi->createShaderModule(vertex_code);
            vk::ShaderModule shader_module_fragment = m_rhi->createShaderModule(fragment_code);

            vk::PipelineShaderStageCreateInfo shader_stages[2] = {};
            shader_stages[0].stage  = vk::ShaderStageFlagBits::eVertex;
            shader_stages[0].pName  = "main";
            shader_stages[0].module = shader_module_vertex;
            shader_stages[1].stage  = vk::ShaderStageFlagBits::eFragment;
            shader_stages[1].pName  = "main";
            shader_stages[1].module = shader_module_fragment;

            auto vertex_binding_descriptions   = MeshVertex::getBindingDescriptions();
            auto vertex_attribute_descriptions = MeshVertex::getAttributeDescriptions();

            vk::PipelineVertexInputStateCreateInfo vertex_input_create_info{};
            vertex_input_create_info.vertexBindingDescriptionCount =
                static_cast<uint32_t>(vertex_binding_descriptions.size());
            vertex_input_create_info.pVertexBindingDescriptions = vertex_binding_descriptions.data();
            vertex_input_create_info.vertexAttributeDescriptionCount =
                static_cast<uint32_t>(vertex_attribute_descriptions.size());
            vertex_input_create_info.pVertexAttributeDescriptions =
                vertex_attribute_descriptions.data();

            vk::PipelineInputAssemblyStateCreateInfo input_assembly_create_info{};
            input_assembly_create_info.topology               = vk::PrimitiveTopology::eTriangleList;
            input_assembly_create_info.primitiveRestartEnable = vk::False;

            vk::PipelineViewportStateCreateInfo viewport_state_create_info{};
            viewport_state_create_info.viewportCount = 1;
            viewport_state_create_info.pViewports    = &viewport;
            viewport_state_create_info.scissorCount  = 1;
            viewport_state_create_info.pScissors     = &scissor;

            vk::PipelineRasterizationStateCreateInfo rasterization_state_create_info{};
            rasterization_state_create_info.depthClampEnable        = vk::False;
            rasterization_state_create_info.rasterizerDiscardEnable = vk::False;
            rasterization_state_create_info.polygonMode             = vk::PolygonMode::eFill;
            rasterization_state_create_info.lineWidth               = 1.0f;
            // 只画背面: 从内侧看到的那一层
            rasterization_state_create_info.cullMode                = vk::CullModeFlagBits::eFront;
            rasterization_state_create_info.frontFace               = vk::FrontFace::eCounterClockwise;
            rasterization_state_create_info.depthBiasEnable         = vk::False;

            vk::PipelineMultisampleStateCreateInfo multisample_state_create_info{};
            multisample_state_create_info.sampleShadingEnable  = vk::False;
            multisample_state_create_info.rasterizationSamples = vk::SampleCountFlagBits::e1;

            vk::PipelineColorBlendAttachmentState color_blend_attachment{};
            color_blend_attachment.colorWriteMask =
                vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
                vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA;
            color_blend_attachment.blendEnable         = vk::True;
            color_blend_attachment.srcColorBlendFactor = vk::BlendFactor::eSrcAlpha;
            color_blend_attachment.dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
            color_blend_attachment.colorBlendOp        = vk::BlendOp::eAdd;
            color_blend_attachment.srcAlphaBlendFactor = vk::BlendFactor::eOne;
            color_blend_attachment.dstAlphaBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
            color_blend_attachment.alphaBlendOp        = vk::BlendOp::eAdd;

            vk::PipelineColorBlendStateCreateInfo color_blend_state_create_info{};
            color_blend_state_create_info.logicOpEnable   = vk::False;
            color_blend_state_create_info.logicOp         = vk::LogicOp::eCopy;
            color_blend_state_create_info.attachmentCount = 1;
            color_blend_state_create_info.pAttachments    = &color_blend_attachment;

            vk::PipelineDepthStencilStateCreateInfo depth_stencil_create_info{};
            depth_stencil_create_info.depthTestEnable       = vk::True;
            depth_stencil_create_info.depthWriteEnable      = vk::False;
            depth_stencil_create_info.depthCompareOp        = vk::CompareOp::eLessOrEqual;
            depth_stencil_create_info.depthBoundsTestEnable = vk::False;
            depth_stencil_create_info.stencilTestEnable     = vk::False;

            std::array<vk::DynamicState, 2> dynamic_states{vk::DynamicState::eViewport,
                                                           vk::DynamicState::eScissor};
            vk::PipelineDynamicStateCreateInfo dynamic_state_create_info{};
            dynamic_state_create_info.dynamicStateCount = static_cast<uint32_t>(dynamic_states.size());
            dynamic_state_create_info.pDynamicStates    = dynamic_states.data();

            vk::GraphicsPipelineCreateInfo graphics_pipeline_create_info{};
            graphics_pipeline_create_info.stageCount          = 2;
            graphics_pipeline_create_info.pStages             = shader_stages;
            graphics_pipeline_create_info.pVertexInputState   = &vertex_input_create_info;
            graphics_pipeline_create_info.pInputAssemblyState = &input_assembly_create_info;
            graphics_pipeline_create_info.pViewportState      = &viewport_state_create_info;
            graphics_pipeline_create_info.pRasterizationState = &rasterization_state_create_info;
            graphics_pipeline_create_info.pMultisampleState   = &multisample_state_create_info;
            graphics_pipeline_create_info.pColorBlendState    = &color_blend_state_create_info;
            graphics_pipeline_create_info.pDepthStencilState  = &depth_stencil_create_info;
            graphics_pipeline_create_info.pDynamicState       = &dynamic_state_create_info;
            graphics_pipeline_create_info.layout =
                m_render_pipelines[_render_pipeline_type_forward_lighting_back].layout;
            graphics_pipeline_create_info.renderPass = m_framebuffer.render_pass;
            graphics_pipeline_create_info.subpass    = _main_camera_subpass_forward_lighting;

            if (!m_rhi->createGraphicsPipeline(
                    graphics_pipeline_create_info,
                    m_render_pipelines[_render_pipeline_type_forward_lighting_back].pipeline)) {
                LOG_ERROR("failed to create forward lighting (back face) pipeline");
            }

            // shader module 仅在创建 pipeline 时使用, 建完即可销毁。
            // 不销毁会导致它在 vkDestroyDevice 前仍然存活 (验证层 VUID-vkDestroyDevice-device-05137)。
            m_rhi->destroyShaderModule(shader_module_vertex);
            m_rhi->destroyShaderModule(shader_module_fragment);

            LOG_INFO("create forward lighting (back face) pipeline end");
        }

        LOG_INFO("setupPipeline end");
    }

    // =========================================================================
    // ring buffer (per frame + per draw call storage buffer)
    // =========================================================================
    void MainCameraPass::initRingBuffer() {
        if (!m_global_render_resource) {
            LOG_ERROR("Global render resource is null!");
            return;
        }

        auto &storage_buffer = m_global_render_resource->_storageBuffer;

        if (!storage_buffer._buffer) {
            m_rhi->createBufferVMA(k_global_storage_buffer_size,
                                   vk::BufferUsageFlagBits::eStorageBuffer |
                                       vk::BufferUsageFlagBits::eTransferDst,
                                   VMA_MEMORY_USAGE_CPU_TO_GPU, storage_buffer._buffer,
                                   storage_buffer._vmaAllocation);
        }

        if (!storage_buffer._mappedData) {
            storage_buffer._mappedData = m_rhi->mapBuffer(storage_buffer._vmaAllocation);
        }

        if (!storage_buffer._buffer || !storage_buffer._mappedData) {
            LOG_ERROR("failed to prepare global storage buffer");
        }
    }

    // =========================================================================
    // descriptor sets
    // =========================================================================
    void MainCameraPass::setupDescriptorSet() {
        setupModelGlobalDescriptorSet();
        setupMaterialDescriptorSet();
        setupGbufferLightingDescriptorSet();
        setupFrameBufferDescriptorSet();
    }

    void MainCameraPass::setupModelGlobalDescriptorSet() {
        LOG_INFO("setupModelGlobalDescriptorSet start");

        if (!m_global_render_resource) {
            LOG_ERROR("Global render resource is null!");
            return;
        }

        auto &storage_buffer = m_global_render_resource->_storageBuffer;

        vk::DescriptorSetAllocateInfo allocate_info{};
        allocate_info.descriptorPool     = m_rhi->getDescriptorPool();
        allocate_info.descriptorSetCount = 1;
        allocate_info.pSetLayouts        = &m_descriptors[_mesh_global].layout;

        if (!m_rhi->allocateDescriptorSets(allocate_info, m_descriptors[_mesh_global].descriptor_set)) {
            LOG_ERROR("failed to allocate mesh global descriptor set");
            return;
        }

        vk::DescriptorBufferInfo perframe_buffer_info{};
        perframe_buffer_info.buffer = storage_buffer._buffer;
        perframe_buffer_info.offset = 0;
        perframe_buffer_info.range  = sizeof(MeshPerframeStorageBufferObject);

        vk::DescriptorBufferInfo perdrawcall_buffer_info{};
        perdrawcall_buffer_info.buffer = storage_buffer._buffer;
        perdrawcall_buffer_info.offset = 0;
        perdrawcall_buffer_info.range  = sizeof(MeshPerdrawcallStorageBufferObject);

        std::vector<vk::WriteDescriptorSet> writes;

        vk::WriteDescriptorSet perframe_write{};
        perframe_write.dstSet          = m_descriptors[_mesh_global].descriptor_set;
        perframe_write.dstBinding      = 0;
        perframe_write.descriptorCount = 1;
        perframe_write.descriptorType  = vk::DescriptorType::eStorageBufferDynamic;
        perframe_write.pBufferInfo     = &perframe_buffer_info;
        writes.push_back(perframe_write);

        vk::WriteDescriptorSet perdrawcall_write{};
        perdrawcall_write.dstSet          = m_descriptors[_mesh_global].descriptor_set;
        perdrawcall_write.dstBinding      = 1;
        perdrawcall_write.descriptorCount = 1;
        perdrawcall_write.descriptorType  = vk::DescriptorType::eStorageBufferDynamic;
        perdrawcall_write.pBufferInfo     = &perdrawcall_buffer_info;
        writes.push_back(perdrawcall_write);

        m_rhi->updateDescriptorSets(writes);

        LOG_INFO("setupModelGlobalDescriptorSet end");
    }

    void MainCameraPass::setupMaterialDescriptorSet() {
        LOG_INFO("setupMaterialDescriptorSet start");

        if (!m_global_render_resource) {
            LOG_ERROR("Global render resource is null!");
            return;
        }

        auto &materials = m_global_render_resource->_materials;

        for (MaterialRenderResource &material : materials) {
            vk::DescriptorSetAllocateInfo allocate_info{};
            allocate_info.descriptorPool     = m_rhi->getDescriptorPool();
            allocate_info.descriptorSetCount = 1;
            allocate_info.pSetLayouts        = &m_descriptors[_mesh_per_material].layout;

            if (!m_rhi->allocateDescriptorSets(allocate_info, material._descriptor_set)) {
                LOG_ERROR("failed to allocate material descriptor set");
                continue;
            }

            vk::DescriptorBufferInfo uniform_buffer_info{};
            uniform_buffer_info.buffer = material._uniform_buffer;
            uniform_buffer_info.offset = 0;
            uniform_buffer_info.range  = sizeof(PBRMaterialUniformObject);

            vk::DescriptorImageInfo image_infos[5] = {};
            image_infos[0] = vk::DescriptorImageInfo(material._sampler, material._base_color_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);
            image_infos[1] = vk::DescriptorImageInfo(material._sampler, material._metallic_roughness_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);
            image_infos[2] = vk::DescriptorImageInfo(material._sampler, material._normal_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);
            image_infos[3] = vk::DescriptorImageInfo(material._sampler, material._occlusion_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);
            image_infos[4] = vk::DescriptorImageInfo(material._sampler, material._emissive_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);

            std::vector<vk::WriteDescriptorSet> writes;

            vk::WriteDescriptorSet uniform_write{};
            uniform_write.dstSet          = material._descriptor_set;
            uniform_write.dstBinding      = 0;
            uniform_write.descriptorCount = 1;
            uniform_write.descriptorType  = vk::DescriptorType::eUniformBuffer;
            uniform_write.pBufferInfo     = &uniform_buffer_info;
            writes.push_back(uniform_write);

            for (uint32_t i = 0; i < 5; ++i) {
                vk::WriteDescriptorSet texture_write{};
                texture_write.dstSet          = material._descriptor_set;
                texture_write.dstBinding      = 1 + i;
                texture_write.descriptorCount = 1;
                texture_write.descriptorType  = vk::DescriptorType::eCombinedImageSampler;
                texture_write.pImageInfo      = &image_infos[i];
                writes.push_back(texture_write);
            }

            m_rhi->updateDescriptorSets(writes);
        }

        LOG_INFO("setupMaterialDescriptorSet end ({} materials)", materials.size());
    }

    void MainCameraPass::setupGbufferLightingDescriptorSet() {
        LOG_INFO("setupGbufferLightingDescriptorSet start");

        // 每张 swapchain image 的 G-Buffer / 深度不同, 需要各自一份 descriptor set
        const auto &swapchain_info = m_rhi->getSwapchainInfo();
        m_lighting_descriptor_sets.assign(swapchain_info.image_views.size(), vk::DescriptorSet{});

        for (size_t image_index = 0; image_index < m_lighting_descriptor_sets.size(); ++image_index) {
            vk::DescriptorSetAllocateInfo allocate_info{};
            allocate_info.descriptorPool     = m_rhi->getDescriptorPool();
            allocate_info.descriptorSetCount = 1;
            allocate_info.pSetLayouts        = &m_descriptors[_deferred_lighting].layout;

            if (!m_rhi->allocateDescriptorSets(allocate_info,
                                               m_lighting_descriptor_sets[image_index])) {
                LOG_ERROR("failed to allocate deferred lighting descriptor set: {}", image_index);
            }
        }
    }

    void MainCameraPass::setupFrameBufferDescriptorSet() {
        LOG_INFO("setupFrameBufferDescriptorSet start");

        if (!m_global_render_resource) {
            LOG_ERROR("Global render resource is null!");
            return;
        }

        auto &storage_buffer = m_global_render_resource->_storageBuffer;

        vk::DescriptorBufferInfo perframe_buffer_info{};
        perframe_buffer_info.buffer = storage_buffer._buffer;
        perframe_buffer_info.offset = 0;
        perframe_buffer_info.range  = sizeof(MeshPerframeStorageBufferObject);

        const vk::Sampler input_attachment_sampler =
            m_rhi->getOrCreateDefaultSampler(Default_Sampler_Nearest);

        for (size_t image_index = 0; image_index < m_lighting_descriptor_sets.size(); ++image_index) {
            if (!m_lighting_descriptor_sets[image_index]) {
                continue;
            }

            const FramebufferAttachment *gbuffer =
                &m_gbuffer_attachments[image_index * _main_camera_pass_custom_attachment_count];

            vk::DescriptorImageInfo input_attachment_infos[4] = {};
            input_attachment_infos[0] = vk::DescriptorImageInfo(
                input_attachment_sampler, gbuffer[_main_camera_pass_gbuffer_a].view,
                vk::ImageLayout::eShaderReadOnlyOptimal);
            input_attachment_infos[1] = vk::DescriptorImageInfo(
                input_attachment_sampler, gbuffer[_main_camera_pass_gbuffer_b].view,
                vk::ImageLayout::eShaderReadOnlyOptimal);
            input_attachment_infos[2] = vk::DescriptorImageInfo(
                input_attachment_sampler, gbuffer[_main_camera_pass_gbuffer_c].view,
                vk::ImageLayout::eShaderReadOnlyOptimal);
            input_attachment_infos[3] = vk::DescriptorImageInfo(
                input_attachment_sampler,
                m_rhi->getDepthImageInfo(static_cast<uint32_t>(image_index)).depth_image_view,
                vk::ImageLayout::eShaderReadOnlyOptimal);

            std::vector<vk::WriteDescriptorSet> writes;

            for (uint32_t i = 0; i < 4; ++i) {
                vk::WriteDescriptorSet input_write{};
                input_write.dstSet          = m_lighting_descriptor_sets[image_index];
                input_write.dstBinding      = i;
                input_write.descriptorCount = 1;
                input_write.descriptorType  = vk::DescriptorType::eInputAttachment;
                input_write.pImageInfo      = &input_attachment_infos[i];
                writes.push_back(input_write);
            }

            vk::WriteDescriptorSet perframe_write{};
            perframe_write.dstSet          = m_lighting_descriptor_sets[image_index];
            perframe_write.dstBinding      = 4;
            perframe_write.descriptorCount = 1;
            perframe_write.descriptorType  = vk::DescriptorType::eStorageBufferDynamic;
            perframe_write.pBufferInfo     = &perframe_buffer_info;
            writes.push_back(perframe_write);

            // binding 5: 环境贴图 (未加载时退化为默认黑色 1x1)
            const auto& env = m_global_render_resource->_environment_map;
            const vk::ImageView env_view =
                env._image_view ? env._image_view
                                : m_global_render_resource->_default_black._image_view;
            const vk::Sampler env_sampler =
                env._sampler_ ? env._sampler_
                              : m_rhi->getOrCreateDefaultSampler(Default_Sampler_Linear);

            vk::DescriptorImageInfo env_info{};
            env_info.sampler     = env_sampler;
            env_info.imageView   = env_view;
            env_info.imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal;

            vk::WriteDescriptorSet env_write{};
            env_write.dstSet          = m_lighting_descriptor_sets[image_index];
            env_write.dstBinding      = 5;
            env_write.descriptorCount = 1;
            env_write.descriptorType  = vk::DescriptorType::eCombinedImageSampler;
            env_write.pImageInfo      = &env_info;
            writes.push_back(env_write);

            // binding 6: 方向光阴影贴图 (未提供时回退到默认黑色纹理, 阴影关闭由 shader 控制)
            const vk::ImageView shadow_view =
                m_shadow_map_view ? m_shadow_map_view
                                  : m_global_render_resource->_default_white._image_view;
            const vk::Sampler shadow_sampler =
                m_shadow_map_sampler ? m_shadow_map_sampler
                                     : m_rhi->getOrCreateDefaultSampler(Default_Sampler_Linear);

            vk::DescriptorImageInfo shadow_info{};
            shadow_info.sampler     = shadow_sampler;
            shadow_info.imageView   = shadow_view;
            shadow_info.imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal;

            vk::WriteDescriptorSet shadow_write{};
            shadow_write.dstSet          = m_lighting_descriptor_sets[image_index];
            shadow_write.dstBinding      = 6;
            shadow_write.descriptorCount = 1;
            shadow_write.descriptorType  = vk::DescriptorType::eCombinedImageSampler;
            shadow_write.pImageInfo      = &shadow_info;
            writes.push_back(shadow_write);

            m_rhi->updateDescriptorSets(writes);
        }

        LOG_INFO("setupFrameBufferDescriptorSet end");
    }

    // =========================================================================
    // framebuffers
    // =========================================================================
    void MainCameraPass::setupSwapchainFramebuffers() {
        const auto &swapchain_info = m_rhi->getSwapchainInfo();

        m_swap_chain_framebuffers.resize(swapchain_info.image_views.size());

        for (size_t i = 0; i < swapchain_info.image_views.size(); ++i) {
            // 每张 image 使用自己的 G-Buffer 和深度
            const FramebufferAttachment *gbuffer =
                &m_gbuffer_attachments[i * _main_camera_pass_custom_attachment_count];

            vk::ImageView framebuffer_attachments[_main_camera_pass_attachment_count] = {
                gbuffer[_main_camera_pass_gbuffer_a].view,
                gbuffer[_main_camera_pass_gbuffer_b].view,
                gbuffer[_main_camera_pass_gbuffer_c].view,
                m_rhi->getDepthImageInfo(static_cast<uint32_t>(i)).depth_image_view,
                swapchain_info.image_views[i],
            };

            vk::FramebufferCreateInfo framebuffer_create_info{};
            framebuffer_create_info.renderPass      = m_framebuffer.render_pass;
            framebuffer_create_info.attachmentCount = _main_camera_pass_attachment_count;
            framebuffer_create_info.pAttachments    = framebuffer_attachments;
            framebuffer_create_info.width           = swapchain_info.extent.width;
            framebuffer_create_info.height          = swapchain_info.extent.height;
            framebuffer_create_info.layers          = 1;

            if (!m_rhi->createFramebuffer(framebuffer_create_info, m_swap_chain_framebuffers[i])) {
                LOG_ERROR("failed to create framebuffer: {}", i);
            }
        }

        LOG_INFO("swapchain framebuffers created: {}", m_swap_chain_framebuffers.size());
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

    void MainCameraPass::drawMeshGbuffer(uint32_t image_index, uint32_t frame_index) {
        (void)image_index;

        if (!m_global_render_resource) {
            return;
        }

        vk::CommandBuffer command_buffer = m_rhi->getCurrentCommandBuffer();

        auto &mesh_buffer = m_global_render_resource->_meshBuffer;
        auto &materials   = m_global_render_resource->_materials;

        if (!mesh_buffer._vertex_position_buffer._buffer_ || !mesh_buffer._index_buffer._buffer_) {
            return;
        }

        // 1. pipeline
        m_rhi->cmdBindPipeline(command_buffer, vk::PipelineBindPoint::eGraphics,
                               m_render_pipelines[_render_pipeline_type_mesh_gbuffer].pipeline);

        // 2. vertex / index buffers (4 个独立顶点流: position / normal+tangent / uv / skin)
        std::vector<vk::Buffer> vertex_buffers = {
            mesh_buffer._vertex_position_buffer._buffer_,
            mesh_buffer._vertex_normal_tangent_buffer._buffer_,
            mesh_buffer._vertex_uv_buffer._buffer_,
            mesh_buffer._vertex_skin_buffer._buffer_};
        std::vector<vk::DeviceSize> vertex_offsets = {0, 0, 0, 0};

        m_rhi->cmdBindVertexBuffers(command_buffer, 0, vertex_buffers, vertex_offsets);
        m_rhi->cmdBindIndexBuffer(command_buffer, mesh_buffer._index_buffer._buffer_,
                                  vk::IndexType::eUint32);

        // 3. draw calls
        //
        //    遍历由 ECS 收集的 _opaque_draw_calls (见 RenderPipeline::preparePassData)。
        //    storage buffer 的 slot 顺序 = 不透明在前、透明在后,
        //    因此 G-Buffer 的 draw_index 直接从 0 开始即可。
        uint32_t draw_index = 0;

        for (const RenderDrawCall& draw_call : m_global_render_resource->_opaque_draw_calls) {
            if (draw_index >= k_max_draw_calls) {
                LOG_ERROR("draw call exceeds k_max_draw_calls");
                return;
            }

            const bool has_material =
                draw_call.material_index >= 0 &&
                draw_call.material_index < static_cast<int32_t>(materials.size()) &&
                static_cast<bool>(materials[draw_call.material_index]._descriptor_set);

            if (has_material && draw_call.index_count > 0) {
                // binding 0: 当前帧的 per-frame 数据
                // binding 1: 当前帧、当前 draw call 的 model matrix
                const std::vector<uint32_t> dynamic_offsets = {
                    static_cast<uint32_t>(frame_index * k_per_frame_section_size),
                    static_cast<uint32_t>(k_per_draw_offset +
                                          frame_index * k_per_draw_frame_stride +
                                          draw_index * k_per_draw_stride)};

                m_rhi->cmdBindDescriptorSets(
                    command_buffer, vk::PipelineBindPoint::eGraphics,
                    m_render_pipelines[_render_pipeline_type_mesh_gbuffer].layout, 0, 1,
                    m_descriptors[_mesh_global].descriptor_set, dynamic_offsets);

                m_rhi->cmdBindDescriptorSets(
                    command_buffer, vk::PipelineBindPoint::eGraphics,
                    m_render_pipelines[_render_pipeline_type_mesh_gbuffer].layout, 1, 1,
                    materials[draw_call.material_index]._descriptor_set);

                m_rhi->cmdDrewIndexed(command_buffer, draw_call.index_count, 1,
                                      draw_call.index_start, 0, 0);
            }

            ++draw_index;
        }
    }

    void MainCameraPass::drawForwardTransparent(uint32_t image_index, uint32_t frame_index) {
        (void)image_index;

        if (!m_global_render_resource) {
            return;
        }

        vk::CommandBuffer command_buffer = m_rhi->getCurrentCommandBuffer();

        auto &mesh_buffer = m_global_render_resource->_meshBuffer;
        auto &materials   = m_global_render_resource->_materials;

        if (!mesh_buffer._vertex_position_buffer._buffer_ || !mesh_buffer._index_buffer._buffer_) {
            return;
        }

        // 1. 收集需要前向渲染的透明 draw call
        //
        //    列表已在 RenderPipeline::preparePassData 中由 ECS 收集并按
        //    与相机的距离从远到近排好序, 这里只需接上正确的 storage buffer slot:
        //    不透明占 [0, opaque_count), 透明从 opaque_count 开始。
        struct TransparentDrawCall {
            uint32_t  draw_index;
            uint32_t  index_count;
            uint32_t  index_start;
            int32_t   material_index;
            float     view_depth;
        };

        std::vector<TransparentDrawCall> transparent_draw_calls;
        transparent_draw_calls.reserve(m_global_render_resource->_transparent_draw_calls.size());

        uint32_t draw_index =
            static_cast<uint32_t>(m_global_render_resource->_opaque_draw_calls.size());

        for (const RenderDrawCall& ecs_draw_call :
             m_global_render_resource->_transparent_draw_calls) {
            const bool has_material =
                ecs_draw_call.material_index >= 0 &&
                ecs_draw_call.material_index < static_cast<int32_t>(materials.size()) &&
                static_cast<bool>(materials[ecs_draw_call.material_index]._descriptor_set);

            if (has_material && ecs_draw_call.index_count > 0) {
                TransparentDrawCall draw_call{};
                draw_call.draw_index     = draw_index;
                draw_call.index_count    = ecs_draw_call.index_count;
                draw_call.index_start    = ecs_draw_call.index_start;
                draw_call.material_index = ecs_draw_call.material_index;
                draw_call.view_depth     = ecs_draw_call.view_depth;

                transparent_draw_calls.push_back(draw_call);
            }

            ++draw_index;
        }

        if (transparent_draw_calls.empty()) {
            return;
        }

        std::vector<vk::Buffer> vertex_buffers = {
            mesh_buffer._vertex_position_buffer._buffer_,
            mesh_buffer._vertex_normal_tangent_buffer._buffer_,
            mesh_buffer._vertex_uv_buffer._buffer_,
            mesh_buffer._vertex_skin_buffer._buffer_};
        std::vector<vk::DeviceSize> vertex_offsets = {0, 0, 0, 0};

        // 3. 分两遍绘制双面透明材质 (与 Unreal/Unity 的透明双面处理一致):
        //    第 1 遍: 只画背面, 先铺出透过玻璃看到的内壁
        //    第 2 遍: 只画正面, 再叠加朝向观察者的外层
        //    如果只画一遍且不剔除, 正反两层会同时混合, 玻璃会显得异常透明、
        //    转向时看不到厚度。
        const vk::Pipeline     *forward_pipelines[2] = {
            &m_render_pipelines[_render_pipeline_type_forward_lighting_back].pipeline,
            &m_render_pipelines[_render_pipeline_type_forward_lighting].pipeline};

        const vk::PipelineLayout *forward_layouts[2] = {
            &m_render_pipelines[_render_pipeline_type_forward_lighting_back].layout,
            &m_render_pipelines[_render_pipeline_type_forward_lighting].layout};

        for (int pass = 0; pass < 2; ++pass) {
            if (!*forward_pipelines[pass] || !*forward_layouts[pass]) {
                continue;
            }

            m_rhi->cmdBindPipeline(command_buffer, vk::PipelineBindPoint::eGraphics,
                                   *forward_pipelines[pass]);

            m_rhi->cmdBindVertexBuffers(command_buffer, 0, vertex_buffers, vertex_offsets);
            m_rhi->cmdBindIndexBuffer(command_buffer, mesh_buffer._index_buffer._buffer_,
                                      vk::IndexType::eUint32);

            for (const TransparentDrawCall &draw_call : transparent_draw_calls) {
                const std::vector<uint32_t> dynamic_offsets = {
                    static_cast<uint32_t>(frame_index * k_per_frame_section_size),
                    static_cast<uint32_t>(k_per_draw_offset +
                                          frame_index * k_per_draw_frame_stride +
                                          draw_call.draw_index * k_per_draw_stride)};

                m_rhi->cmdBindDescriptorSets(
                    command_buffer, vk::PipelineBindPoint::eGraphics, *forward_layouts[pass], 0, 1,
                    m_descriptors[_mesh_global].descriptor_set, dynamic_offsets);

                m_rhi->cmdBindDescriptorSets(
                    command_buffer, vk::PipelineBindPoint::eGraphics, *forward_layouts[pass], 1, 1,
                    materials[draw_call.material_index]._descriptor_set);

                m_rhi->cmdDrewIndexed(command_buffer, draw_call.index_count, 1,
                                      draw_call.index_start, 0, 0);
            }
        }
    }

    void MainCameraPass::drawDeferredLighting(uint32_t image_index, uint32_t frame_index) {
        if (image_index >= m_lighting_descriptor_sets.size() ||
            !m_lighting_descriptor_sets[image_index]) {
            LOG_ERROR("invalid deferred lighting descriptor set: {}", image_index);
            return;
        }

        vk::CommandBuffer command_buffer = m_rhi->getCurrentCommandBuffer();

        m_rhi->cmdBindPipeline(command_buffer, vk::PipelineBindPoint::eGraphics,
                               m_render_pipelines[_render_pipeline_type_deferred_lighting].pipeline);

        // binding 4 是 dynamic storage buffer, 偏移到当前帧的 per-frame 数据
        const std::vector<uint32_t> dynamic_offsets = {
            static_cast<uint32_t>(frame_index * k_per_frame_section_size)};

        m_rhi->cmdBindDescriptorSets(
            command_buffer, vk::PipelineBindPoint::eGraphics,
            m_render_pipelines[_render_pipeline_type_deferred_lighting].layout, 0, 1,
            m_lighting_descriptor_sets[image_index], dynamic_offsets);

        // fullscreen triangle
        m_rhi->cmdDraw(command_buffer, 3, 1, 0, 0);
    }

}

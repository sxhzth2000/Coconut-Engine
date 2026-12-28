//
// MainCameraPass: 附件 / render pass / descriptor layout / pipeline 创建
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

    namespace {
        // 与 G-Buffer 附件一一对应
        constexpr vk::Format k_gbuffer_a_format = vk::Format::eR8G8B8A8Unorm;  // world normal + AO
        constexpr vk::Format k_gbuffer_b_format = vk::Format::eR8G8B8A8Unorm;  // metallic / roughness / specular
        constexpr vk::Format k_gbuffer_c_format = vk::Format::eR8G8B8A8Srgb;   // albedo

        // 说明: 透明/不透明的分流已移到 ECS 侧
        // (RenderScene::collectDrawCalls 按 submesh 材质的 alpha_mode 分到
        //  _transparent_draw_calls), 这里不再需要按 alpha_mode 判定。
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

        createMeshGbufferPipeline();
        createDeferredLightingPipeline();
        createForwardLightingPipeline();
        createForwardLightingBackPipeline();

        LOG_INFO("setupPipeline end");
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

}  // namespace Coconut

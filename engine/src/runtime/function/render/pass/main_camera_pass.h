//
// Created by TanHao on 2025/12/24.
//
#pragma once

#include <cstdint>
#include <vector>

#include <vulkan/vulkan.hpp>

#include <VulkanMemoryAllocator/include/vk_mem_alloc.h>

#include "runtime/function/render/common/render_common.h"
#include "runtime/function/render/pipeline/render_pass.h"

namespace Coconut {

    class RHI;
    class VulkanRHI;
    class RenderPass;

    struct MainCameraPassInitInfo : RenderPassInitInfo
    {
        bool enble_fxaa;
    };


    enum attachment {
        _main_camera_pass_gbuffer_a = 0,
        _main_camera_pass_gbuffer_b = 1,
        _main_camera_pass_gbuffer_c = 2,
        _main_camera_pass_depth = 3,
        // this depth create in rhi, so all Vulkan Render_pass can use it, exception: shadow depth uses its own depth
        _main_camera_pass_swap_chain_image = 4,  // come from rhi use "get_swap_chain_image"
        _main_camera_pass_custom_attachment_count = 3,
        _main_camera_pass_attachment_count = 5,
    };


    enum {
        _main_camera_subpass_gbuffer = 0,
        _main_camera_subpass_deferred_lighting,
        // 前向渲染透明材质: 在延迟光照结果之上做 alpha 混合
        _main_camera_subpass_forward_lighting,
        /*
        _main_camera_subpass_tone_mapping,
        _main_camera_subpass_color_grading,
        _main_camera_subpass_fxaa,
        _main_camera_subpass_ui,
        _main_camera_subpass_combine_ui,
        */
        _main_camera_subpass_count
    };

    enum pipeline_layout_type {
        _render_pipeline_type_mesh_gbuffer = 0,
        _render_pipeline_type_deferred_lighting,
        _render_pipeline_type_forward_lighting,
        // 双面透明材质的第 1 遍: 只画背面 (剔除正面)
        _render_pipeline_type_forward_lighting_back,
        _render_pipeline_type_count
    };

    // set = 0: per frame / per draw call storage buffer
    // set = 1: per material (uniform buffer + 5 textures)
    // set = 2 (deferred lighting, only set 0): g-buffer input attachments + per frame data
    enum LayoutType : uint8_t {
        _mesh_global = 0,
        _mesh_per_material,
        _deferred_lighting,
        _layout_type_count
    };


    class MainCameraPass : public RenderPass {
    public:
        MainCameraPass() = default;

        ~MainCameraPass() = default;

        void init(const RenderPassInitInfo* info) override final;

        // 释放 init() 创建的全部 GPU 资源。
        // 必须在 RHI 销毁 (device 仍在) 之前调用; 可重复调用。
        void destroy();

        // swapchain 重建后, 重建与 swapchain image 绑定的资源:
        //   G-Buffer attachments / framebuffer / deferred lighting descriptor set
        // pipeline / render pass / descriptor set layout / 材质不依赖 image, 不重建。
        void recreateSwapchainResources();

        // 材质数量变化后重建材质 descriptor set (运行时追加图元时会调用)
        void refreshMaterialDescriptors();

        void setupAttachments();

        void setupRenderPass();

        void setupDescriptorSetLayout();

        void setupPipeline();

        void initRingBuffer();

        //
        void setupDescriptorSet();

        void setupModelGlobalDescriptorSet();      // pre frame set
        void setupMaterialDescriptorSet();
        void setupGbufferLightingDescriptorSet();  // deferred lighting  set
        void setupFrameBufferDescriptorSet();      // input attachment set

        void setupSwapchainFramebuffers();

        //

        // image_index : swapchain image 索引 (G-Buffer / 深度 / framebuffer)
        // frame_index : in-flight frame 索引 (command buffer / storage buffer 区域)
        void draw(uint32_t image_index, uint32_t frame_index);

        // 每帧在命令录制之前调用 (由 RenderPipeline)。
        // 处理运行时资源变化导致的 descriptor 更新: 新材质、环境贴图重载等。
        // 不能在 draw() 里做: 那时 command buffer 已录入, 更新 descriptor 会触发
        // VUID-vkUpdateDescriptorSets-None-03047 (set in use by pending command buffer)。
        void updateRuntimeDescriptors();

        void setShadowResources(vk::ImageView view, vk::Sampler sampler);

        void drawMeshGbuffer(uint32_t image_index, uint32_t frame_index);
        void drawDeferredLighting(uint32_t image_index, uint32_t frame_index);
        void drawForwardTransparent(uint32_t image_index, uint32_t frame_index);

    private:
        // 各图形管线创建 (定义在 main_camera_pass_pipelines.cpp)
        void createMeshGbufferPipeline();
        void createDeferredLightingPipeline();
        void createForwardLightingPipeline();
        void createForwardLightingBackPipeline();

        std::vector<vk::Framebuffer> m_swap_chain_framebuffers;

        // 每张 swapchain image 一套 G-Buffer, 支持 3 帧在飞
        std::vector<FramebufferAttachment> m_gbuffer_attachments;

        // 每张 swapchain image 一个 deferred lighting descriptor set (输入附件不同)
        std::vector<vk::DescriptorSet> m_lighting_descriptor_sets;

        // 环境贴图代数: 变化时需重绑 lighting descriptor 的 binding 5
        uint32_t m_last_environment_generation{0};

        // 方向光阴影贴图 (由 DirectLightShadowPass 提供)
        vk::ImageView m_shadow_map_view{nullptr};
        vk::Sampler   m_shadow_map_sampler{nullptr};
    };
}

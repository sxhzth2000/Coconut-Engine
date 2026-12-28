//
// DirectLightShadowPass: directional light shadow map (depth-only)
//
#pragma once

#include <cstdint>
#include <vector>

#include <vulkan/vulkan.hpp>
#include <VulkanMemoryAllocator/include/vk_mem_alloc.h>
#include <glm/glm.hpp>

#include "runtime/function/render/pipeline/render_pass.h"
#include "runtime/function/render/common/render_common.h"

namespace Coconut {

    struct DirectLightShadowPassInitInfo : RenderPassInitInfo {
        uint32_t shadow_map_width  = 4096;
        uint32_t shadow_map_height = 4096;
    };

    class DirectLightShadowPass : public RenderPass {
    public:
        void init(const RenderPassInitInfo* info) override final;
        void destroy();

        // 记录阴影贴图渲染命令 (在主相机 pass 之前调用)
        void draw(uint32_t frame_index);

        vk::ImageView shadowImageView() const { return m_shadow_attachment.view; }
        vk::Sampler   shadowSampler() const { return m_shadow_sampler; }
        bool          isReady() const { return m_ready; }

        // 由 RenderPipeline 每帧设置 (基于方向光方向/场景相机)
        void setLightSpaceMatrix(const glm::mat4& m) { m_light_space_matrix = m; }
        const glm::mat4& lightSpaceMatrix() const { return m_light_space_matrix; }

    private:
        void setupShadowMap();
        void setupRenderPass();
        void setupDescriptorSetLayout();
        void setupPipeline();
        void setupFramebuffer();
        void setupDescriptorSet();

    private:
        uint32_t m_shadow_map_width{4096};
        uint32_t m_shadow_map_height{4096};
        bool     m_ready{false};

        glm::mat4 m_light_space_matrix{1.0f};

        FramebufferAttachment m_shadow_attachment{};
        vk::Sampler           m_shadow_sampler{nullptr};
        vk::Framebuffer       m_shadow_framebuffer{nullptr};

        // local descriptor: set 0 = per-draw storage buffer (dynamic), plus push/ubo not needed;
        // we reuse global per-draw buffer from RenderResource (binding 1) and provide light VP via push constant.
        vk::DescriptorSetLayout m_set_layout{nullptr};
        vk::DescriptorSet       m_descriptor_set{nullptr};
        vk::PipelineLayout      m_pipeline_layout{nullptr};
        vk::Pipeline            m_pipeline{nullptr};
        vk::RenderPass          m_render_pass{nullptr};
    };

} // namespace Coconut

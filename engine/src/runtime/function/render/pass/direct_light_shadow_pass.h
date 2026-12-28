//
// DirectLightShadowPass: directional light cascaded shadow map (depth-only)
//
// 一张 4096x4096 (k_shadow_atlas_size) D32 图集按 2x2 切成 k_shadow_cascade_count (4) 个 tile,
// 每级级联用 viewport/scissor 写自己的 tile, 由 RenderPipeline 每帧提供
// 各级的光空间矩阵 (近级覆盖小范围高密度, 远级覆盖大范围)。
//
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include <vulkan/vulkan.hpp>
#include <VulkanMemoryAllocator/include/vk_mem_alloc.h>
#include <glm/glm.hpp>

#include "runtime/function/render/pipeline/render_pass.h"
#include "runtime/function/render/common/render_common.h"

namespace Coconut {

    struct DirectLightShadowPassInitInfo : RenderPassInitInfo {
        uint32_t shadow_map_width  = k_shadow_atlas_size;
        uint32_t shadow_map_height = k_shadow_atlas_size;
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

        // 由 RenderPipeline 每帧设置: 每级级联的光空间裁剪矩阵 (基于方向光/场景相机拟合)
        void setLightSpaceMatrices(const std::array<glm::mat4, k_shadow_cascade_count>& matrices) {
            m_light_space_matrices = matrices;
        }
        const std::array<glm::mat4, k_shadow_cascade_count>& lightSpaceMatrices() const {
            return m_light_space_matrices;
        }

        // 每级级联对应的相机视锥切片 8 角点 (已是各级 light_space_matrix 的 clip/NDC 坐标),
        // 用于阴影投射物剔除: 只有阴影能落入该切片接收区域的物体才需要绘制。
        void setCascadeSliceCorners(
            const std::array<std::array<glm::vec3, 8>, k_shadow_cascade_count>& corners) {
            m_slice_corners = corners;
            m_has_slice_corners = true;
        }

    private:
        void setupShadowMap();
        void setupRenderPass();
        void setupDescriptorSetLayout();
        void setupPipeline();
        void setupFramebuffer();
        void setupDescriptorSet();

    private:
        uint32_t m_shadow_map_width{k_shadow_atlas_size};
        uint32_t m_shadow_map_height{k_shadow_atlas_size};
        bool     m_ready{false};

        std::array<glm::mat4, k_shadow_cascade_count> m_light_space_matrices{};
        std::array<std::array<glm::vec3, 8>, k_shadow_cascade_count> m_slice_corners{};
        bool m_has_slice_corners{false};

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

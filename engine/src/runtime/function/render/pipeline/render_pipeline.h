//
// Created by TanHao on 2026/1/12.
//


#pragma once

#include <chrono>

#include "runtime/function/render/pass/ui_pass.h"
#include "render_pipeline_base.h"

namespace Coconut {
    class DirectLightShadowPass;
    class RenderPipeline : public RenderPipelineBase {

        friend class RenderSystem;

    public:
        virtual void init(RenderPipelineInitInfo init_info) override;
        virtual void destroy() override;
        virtual void recreateSwapchainResources() override;

        // 每帧在场景逻辑之前调用: 推进 ImGui NewFrame, 供 InputSystem 路由使用
        void beginFrame() override;
        // 提前返回路径调用: 结束 ImGui 帧 (避免 NewFrame 断言)
        void endFrame() override;
        virtual bool preparePassData(std::shared_ptr<RenderResourceBase> render_resource) override final;
        virtual void forwardRender(std::shared_ptr<RHI> rhi, std::shared_ptr<RenderResourceBase> render_resource) override final;
        virtual bool deferredRender(std::shared_ptr<RHI> rhi, std::shared_ptr<RenderResourceBase> render_resource) override final;

    private:
        float m_elapsed_time{0.0f};

        // 上一次的材质数量, 用于检测运行时新增材质
        uint32_t m_last_material_count{0};

        std::shared_ptr<DirectLightShadowPass> m_direct_light_shadow_pass;

        // UI
        UIRenderSettings m_ui_settings;
        UIRenderStats    m_ui_stats;
    };
}

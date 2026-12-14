//
// Created by TanHao on 2026/1/12.
//


#pragma once
#include <memory>

#include "render_pass_base.h"
namespace Coconut {
    struct RenderPipelineInitInfo
    {
        bool                                enable_fxaa {false};
        std::shared_ptr<RenderResourceBase> render_resource;
    };

    class RenderPipelineBase {
    public:
        friend class RenderSystem;

        virtual ~RenderPipelineBase() = default;

        virtual void init(RenderPipelineInitInfo init_info) =0;

        // 释放 init() 创建的全部 GPU 资源 (各 pass 的 render pass/pipeline/framebuffer)。
        // 必须在 RHI 销毁之前调用; 可重复调用。
        virtual void destroy() = 0;

        // 每帧在场景逻辑之前调用: 推进 ImGui NewFrame, 供 InputSystem 路由使用
        virtual void beginFrame() = 0;
        // 提前返回路径调用: 结束 ImGui 帧 (避免 NewFrame 断言)
        virtual void endFrame() = 0;

        // swapchain 重建后, 重建各 pass 中与 image 绑定的资源
        // (G-Buffer / framebuffer / input attachment descriptor set)。
        virtual void recreateSwapchainResources() = 0;

        // 返回 false 表示场景无效 (如没有相机), 应跳过本帧渲染 (黑屏)
        virtual bool preparePassData(std::shared_ptr<RenderResourceBase> render_resource)=0;
        virtual void forwardRender(std::shared_ptr<RHI> rhi, std::shared_ptr<RenderResourceBase> render_resource)=0;
        // 返回 false 表示 present 失败 / swapchain 过期, 调用方应重建后重试
        virtual bool deferredRender(std::shared_ptr<RHI> rhi, std::shared_ptr<RenderResourceBase> render_resource)=0;

    protected:
        std::shared_ptr<RHI> m_rhi;
        //TODO  shadow pass
        //  direct_light_shadow_pass
        //  point_light_shadow_pass


        std::shared_ptr<RenderPassBase> m_main_camera_pass;
        std::shared_ptr<RenderPassBase> m_ui_pass;
    };
}
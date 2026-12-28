//
// Created by TanHao on 2025/12/23.
//

#pragma once
#include <memory>
#include "runtime/function/render/render_swap_context.h"

namespace Coconut {
    class CameraController;
    class RenderResourceBase;
    class RenderPipelineBase;
    class MainCameraPass;
    class RHI;
    class VulkanRHI;
    class WindowSystem;
    class PhysicsSystem;
    class LuaSystem;
    struct RenderSystemInitInfo {
        std::shared_ptr<WindowSystem> window_system;

    };

    class RenderSystem {
    public:
        void initialize(RenderSystemInitInfo init_info);
        void tick();
        void processSwapData();

        // 逆序销毁渲染管线、资源与 RHI。
        // 必须在 WindowSystem 销毁之前调用 (surface 依赖 GLFW 窗口)。
        // 可重复调用。
        void destroy();

        // 物理系统 (由 RenderSystem 拥有, 绑定当前场景的 RenderScene)
        std::shared_ptr<PhysicsSystem> physicsSystem() const { return m_physics_system; }

        // Lua 脚本系统 (由 RenderSystem 拥有, 绑定当前场景的 RenderScene)
        std::shared_ptr<LuaSystem> luaSystem() const { return m_lua_system; }

    private:
        // 重建 swapchain 及各 pass 中与 image 绑定的资源。
        // 返回 false 表示当前不可重建 (最小化 / 失败), 调用方应跳过本帧。
        bool recreateSwapchain();

        bool m_initialized{false};

        // 已同步到上层的 swapchain 代数。与 RHI 的 getSwapchainGeneration()
        // 不一致时说明 swapchain 已重建, 需要重建各 pass 的 image 相关资源。
        uint32_t m_synced_swapchain_generation{0};

        std::shared_ptr<RHI> m_rhi;
        std::shared_ptr<RenderPipelineBase> m_render_pipeline;
        std::shared_ptr<RenderResourceBase> m_render_resource;
        std::shared_ptr<WindowSystem>       m_window_system;
        // 相机控制器: 输入 -> 修改相机 Transform (位于 function/camera/)
        std::shared_ptr<CameraController>   m_camera_controller;
        // 物理系统: Jolt 封装 + ECS 刚体同步 (位于 function/physics/)
        std::shared_ptr<PhysicsSystem>      m_physics_system;
        // Lua 脚本系统: 执行 LuaScriptComponent (位于 function/script/)
        std::shared_ptr<LuaSystem>          m_lua_system;

        // 窗口在首帧 present 之后才显示, 避免 Windows 默认白色背景闪烁
        bool m_first_frame_presented{false};

    };
}
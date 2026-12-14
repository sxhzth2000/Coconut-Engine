//
// Created by TanHao on 2025/12/23.
//

#include "engine.h"

#include "function/global/global_context.h"
#include "function/render/window_system.h"
#include "runtime/core/base/macro.h"
#include "runtime/core/input/input_system.h"
#include "runtime/core/time/time_system.h"

namespace Coconut {
    void CoconutEngine::init() {

        g_runtime_global_context.startSystems();

        m_log_system    = g_runtime_global_context.m_logger_system;
        m_window_system = g_runtime_global_context.m_window_system;
        m_render_system = g_runtime_global_context.m_render_system;
        m_time_system   = g_runtime_global_context.m_time_system;
    }

    void CoconutEngine::run() {

        while (!m_window_system->shouldClose()) {
            // 1. 统一时间: 先推进时间系统, 后续所有逻辑都用它的 delta
            m_time_system->tick();

            // 2. 事件轮询
            m_window_system->pullEvents();

            // 3. 渲染一帧 (内部会更新 InputSystem 的路由状态)
            m_render_system->tick();

            // 4. Escape 退出: 通过 InputSystem 查询,
            //    ImGui 捕获键盘时 (正在输入文本) 不生效。
            if (auto input_system = g_runtime_global_context.m_input_system) {
                if (input_system->wasKeyPressed(GLFW_KEY_ESCAPE)) {
                    break;
                }
            }

            ++frame_count;
        }

        // 主循环结束后立即释放 GPU 资源, 而不是等到进程退出
        shutdown();
    }

    void CoconutEngine::shutdown() {
        // 释放本地引用, 让 RuntimeGlobalContext 成为唯一持有者
        m_render_system.reset();
        m_window_system.reset();
        m_time_system.reset();
        m_log_system.reset();

        g_runtime_global_context.shutdownSystems();
    }

    CoconutEngine::~CoconutEngine() {
        // 兜底: run() 没有走到 shutdown() (例如异常退出) 时也能清理
        shutdown();
    }
}

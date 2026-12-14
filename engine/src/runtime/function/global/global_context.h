#pragma once

#include <string>
#include <memory>

#include "runtime/function/render/render_system.h"



namespace Coconut {
    class LogSystem;
    class WindowSystem;
    class RenderSystem;
    class TimeSystem;
    class ResourceManager;
    class InputSystem;


    class RuntimeGlobalContext {
    public:
        RuntimeGlobalContext() = default;
        ~RuntimeGlobalContext();

        // 禁止拷贝: 全局上下文是单例语义
        RuntimeGlobalContext(const RuntimeGlobalContext&)            = delete;
        RuntimeGlobalContext& operator=(const RuntimeGlobalContext&) = delete;

        // create all global systems and initialize these systems
        void startSystems();

        // destroy all global systems (逆序, 可重复调用)
        void shutdownSystems();

        bool isRunning() const { return m_started; }

        //
        std::shared_ptr<LogSystem> m_logger_system;
        std::shared_ptr<WindowSystem> m_window_system;
        std::shared_ptr<RenderSystem> m_render_system;
        // 统一时间源: delta time / 总时长 / FPS
        std::shared_ptr<TimeSystem> m_time_system;
        // 统一输入源: 路由 (UI / 场景) + 事件分发
        std::shared_ptr<InputSystem> m_input_system;
        // 资源系统: 二进制导入 / 缓存 / 异步 / 热重载
        std::shared_ptr<ResourceManager> m_resource_manager;

    private:
        bool m_started{false};
    };

    extern RuntimeGlobalContext g_runtime_global_context;
}

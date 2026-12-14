//
// Created by TanHao on 2025/12/23.
//
#pragma once
#include <memory>

namespace Coconut {
    class WindowSystem;
    class LogSystem;
    class RenderSystem;
    class TimeSystem;

    class CoconutEngine {
    public:
        CoconutEngine()=default;
        ~CoconutEngine();

        void init();
        void run();

        // 显式关闭所有系统 (逆序)。可重复调用。
        // 不调用也不会泄漏: 析构函数会兜底。
        void shutdown();

        std::shared_ptr<WindowSystem> m_window_system;
        std::shared_ptr<LogSystem> m_log_system;
        std::shared_ptr<RenderSystem> m_render_system;
        std::shared_ptr<TimeSystem> m_time_system;
    public:
        int frame_count = 0;

    };
}


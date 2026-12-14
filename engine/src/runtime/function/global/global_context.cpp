
#include "global_context.h"

// #include "runtime/function/render/window_system.h"
// #include "runtime/function/render/render_system.h"
#include "runtime/core/base/macro.h"
#include "runtime/core/log/log_system.h"
#include "runtime/core/meta/reflection/reflection_register.h"
#include "runtime/core/time/time_system.h"
#include "runtime/core/input/input_system.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/function/render/window_system.h"

namespace Coconut {
    RuntimeGlobalContext g_runtime_global_context;

    void RuntimeGlobalContext::startSystems() {

        if (m_started) {
            LOG_WARN("startSystems called twice, ignoring");
            return;
        }

        // 注册反射类型 (由 meta_parser 自动生成的 _generated 代码)
        Coconut::Reflection::TypeMetaRegister::metaRegister();

        m_logger_system = std::make_shared<LogSystem>();
        m_window_system = std::make_shared<WindowSystem>();
        m_time_system   = std::make_shared<TimeSystem>();
        m_input_system  = std::make_shared<InputSystem>();
        m_resource_manager = std::make_shared<ResourceManager>();
        m_render_system = std::make_shared<RenderSystem>();

        WindowCreateInfo window_create_info;
        m_window_system->initialize(window_create_info);

        RenderSystemInitInfo render_init_info;
        render_init_info.window_system = m_window_system;
        m_render_system->initialize(render_init_info);

        m_started = true;
    }

    void RuntimeGlobalContext::shutdownSystems() {

        if (!m_started) {
            return;
        }

        // 销毁顺序必须与 startSystems 严格相反:
        //   render (持有 RHI / surface) -> window (surface 依赖 GLFW 窗口) -> log
        //
        // render 必须先于 window: Vulkan surface 由 GLFW 窗口创建,
        // 窗口先销毁会让 vkDestroySurfaceKHR 访问无效的 HWND/NSWindow。

        if (m_render_system) {
            m_render_system->destroy();
            m_render_system.reset();
        }

        // 时间系统无 GPU 资源, 放在 render 之后、window 之前
        m_time_system.reset();

        // 输入系统持有 window_system 裸指针, 必须在 window 之前销毁
        m_input_system.reset();

        // 资源系统持有 CPU 侧数据, 在 render 之后销毁
        m_resource_manager.reset();

        if (m_window_system) {
            m_window_system.reset();
        }

        // 日志最后销毁: 前面所有模块的清理日志都还要用它
        if (m_logger_system) {
            m_logger_system.reset();
        }

        m_started = false;
    }

    RuntimeGlobalContext::~RuntimeGlobalContext() {
        // RAII 兜底: 即使 engine 没有显式 shutdown 也能正确释放。
        // 注意此时静态析构阶段, 日志系统可能已经不可用, 所以不打印日志。
        shutdownSystems();
    }
}



//
// Created by TanHao on 2025/12/23.
//

#include "window_system.h"

#include "runtime/core/base/macro.h"
namespace Coconut {
    WindowSystem::~WindowSystem() {
        // 防御: initialize 可能中途失败, 此时 m_window 为空
        if (m_window) {
            glfwDestroyWindow(m_window);
            m_window = nullptr;
        }
        glfwTerminate();
    }

    void WindowSystem::initialize(WindowCreateInfo create_info) {

        m_width=create_info.width;
        m_height=create_info.height;
        m_is_fullscreen = create_info.is_fullscreen;

        // 1. 初始化 GLFW
        if (!glfwInit()) {
            LOG_ERROR("Failed to initialize GLFW");
            return;
        }

        // 2. 设置使用 Vulkan
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);

        // 允许用户改变窗口大小; 渲染层通过 framebuffer 尺寸回调重建 swapchain
        glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

        // 先创建隐藏窗口: 首帧 present 之后再显示。
        // Windows 在窗口可见且尚未 present 时会用默认白色背景擦除客户区,
        // 隐藏窗口可以彻底避免 "先白后黑" 的闪烁。
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

        // 3. 创建窗口
        // 全屏: 用主显示器的当前视频模式创建无边框全屏窗口 (分辨率跟随桌面)。
        // 窗口化: 按 create_info 的 width/height 创建。
        GLFWmonitor* monitor = nullptr;
        if (m_is_fullscreen) {
            monitor = glfwGetPrimaryMonitor();
            const GLFWvidmode* mode = monitor ? glfwGetVideoMode(monitor) : nullptr;
            if (mode) {
                m_width  = mode->width;
                m_height = mode->height;
            } else {
                LOG_WARN("WindowSystem: no primary monitor/video mode, falling back to windowed mode");
                m_is_fullscreen = false;
                monitor = nullptr;
            }
        }
        m_window = glfwCreateWindow(m_width, m_height, m_title.c_str(), monitor, nullptr);
        if (!m_window) {
            LOG_ERROR("Failed to create GLFW window");
            glfwTerminate();
            return ;
        }

        LOG_INFO("Created GLFW window ({}x{}, {})", m_width, m_height,
                 m_is_fullscreen ? "fullscreen" : "windowed");

        // Setup input callbacks
        glfwSetWindowUserPointer(m_window, this);
        glfwSetWindowCloseCallback(m_window, windowCloseCallback);
        glfwSetFramebufferSizeCallback(m_window, framebufferSizeCallback);
        glfwSetKeyCallback(m_window, keyCallback);
        glfwSetMouseButtonCallback(m_window, mouseButtonCallback);
        glfwSetCursorPosCallback(m_window, cursorPositionCallback);
        glfwSetScrollCallback(m_window, scrollCallback);
        // 文件拖放 (从资源管理器拖入窗口)
        glfwSetDropCallback(m_window, dropCallback);


    }

    void WindowSystem::framebufferSizeCallback(GLFWwindow* window, int width, int height) {
        auto* self = static_cast<WindowSystem*>(glfwGetWindowUserPointer(window));
        if (!self) {
            return;
        }

        self->m_width  = width;
        self->m_height = height;

        // 最小化时 framebuffer 会变成 0x0, 这时不应触发重建
        if (width == 0 || height == 0) {
            return;
        }

        self->m_framebuffer_resized = true;
    }

    void WindowSystem::getFramebufferSize(int& width, int& height) const {
        width  = 0;
        height = 0;

        if (m_window) {
            glfwGetFramebufferSize(m_window, &width, &height);
        }
    }

    void WindowSystem::pullEvents() {
        // 每帧开始时清除"本帧刚按下"状态
        for (int i = 0; i <= GLFW_KEY_LAST; ++i) {
            m_keys_pressed[i] = false;
        }
        m_mouse_dx = 0.0;
        m_mouse_dy = 0.0;

        glfwPollEvents();
    }

    bool WindowSystem::isKeyDown(int key) const {
        if (key < 0 || key > GLFW_KEY_LAST) {
            return false;
        }
        return m_keys[key];
    }

    bool WindowSystem::wasKeyPressed(int key) const {
        if (key < 0 || key > GLFW_KEY_LAST) {
            return false;
        }
        return m_keys_pressed[key];
    }

    void WindowSystem::getMousePosition(double& x, double& y) const {
        x = m_mouse_x;
        y = m_mouse_y;
    }

    bool WindowSystem::isMouseButtonDown(int button) const {
        if (button < 0 || button > GLFW_MOUSE_BUTTON_LAST) {
            return false;
        }
        return m_mouse_buttons[button];
    }

    void WindowSystem::getMouseDelta(double& dx, double& dy) const {
        dx = m_mouse_dx;
        dy = m_mouse_dy;
    }

    void WindowSystem::clearMouseDelta() {
        m_mouse_dx = 0.0;
        m_mouse_dy = 0.0;
    }

    void WindowSystem::show() {
        if (!m_window || m_visible) {
            return;
        }

        glfwShowWindow(m_window);
        glfwFocusWindow(m_window);
        m_visible = true;
    }

    void WindowSystem::minimize() {
        if (m_window) {
            glfwIconifyWindow(m_window);
        }
    }

    void WindowSystem::restore() {
        if (m_window) {
            glfwRestoreWindow(m_window);
        }
    }

    GLFWwindow* WindowSystem::getWindow() const { return m_window; }

    void WindowSystem::keyCallback(GLFWwindow *window, int key, int scancode, int action, int mods) {
        (void)scancode;
        (void)mods;

        auto* self = static_cast<WindowSystem*>(glfwGetWindowUserPointer(window));
        if (!self) {
            return;
        }

        if (key < 0 || key > GLFW_KEY_LAST) {
            return;
        }

        if (action == GLFW_PRESS) {
            // 只在从未按下 -> 按下时标记"本帧刚按下"
            if (!self->m_keys[key]) {
                self->m_keys_pressed[key] = true;
            }
            self->m_keys[key] = true;
        } else if (action == GLFW_RELEASE) {
            self->m_keys[key] = false;
        }
        // GLFW_REPEAT: 保持按下, 不标记 pressed
    }

    void WindowSystem::mouseButtonCallback(GLFWwindow *window, int button, int action, int mods) {
        (void)mods;

        auto* self = static_cast<WindowSystem*>(glfwGetWindowUserPointer(window));
        if (!self) {
            return;
        }

        if (button < 0 || button > GLFW_MOUSE_BUTTON_LAST) {
            return;
        }

        self->m_mouse_buttons[button] = (action == GLFW_PRESS);
    }

    void WindowSystem::cursorPositionCallback(GLFWwindow *window, double xpos, double ypos) {
        auto* self = static_cast<WindowSystem*>(glfwGetWindowUserPointer(window));
        if (!self) {
            return;
        }

        // 第一次回调时只记录位置, 不产生巨大 delta
        if (self->m_mouse_x == 0.0 && self->m_mouse_y == 0.0) {
            self->m_mouse_x = xpos;
            self->m_mouse_y = ypos;
            return;
        }

        self->m_mouse_dx += xpos - self->m_mouse_x;
        self->m_mouse_dy += ypos - self->m_mouse_y;
        self->m_mouse_x = xpos;
        self->m_mouse_y = ypos;
    }

    void WindowSystem::scrollCallback(GLFWwindow *window, double xoffset, double yoffset) {
        LOG_INFO("scroll x:{0} y:{1}",xoffset,yoffset);
    }

    void WindowSystem::dropCallback(GLFWwindow* window, int path_count, const char* paths[]) {
        WindowSystem* window_system = static_cast<WindowSystem*>(glfwGetWindowUserPointer(window));
        if (!window_system || !paths) {
            return;
        }

        for (int i = 0; i < path_count; ++i) {
            if (paths[i]) {
                window_system->m_dropped_files.emplace_back(paths[i]);
                LOG_INFO("dropped file: {}", paths[i]);
            }
        }
    }

    std::vector<std::string> WindowSystem::consumeDroppedFiles() {
        std::vector<std::string> result;
        result.swap(m_dropped_files);
        return result;
    }

    bool WindowSystem::shouldClose() {
        return glfwWindowShouldClose(m_window);
    };
}


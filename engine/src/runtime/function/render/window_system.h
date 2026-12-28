//
// Created by TanHao on 2025/12/23.
//

#pragma once
#include <string>
#include <vector>
#include <GLFW/glfw3.h>

namespace Coconut {
    struct WindowCreateInfo
    {
        int         width{1280};
        int         height{720};
        std::string title{"CoconutEngine"};
        // 默认全屏 (桌面分辨率无边框全屏)；置 false 则使用上面的 width/height 窗口化
        bool        is_fullscreen{true};
    };

    class WindowSystem {
    public:
        WindowSystem()=default;
        ~WindowSystem();
        void initialize(WindowCreateInfo create_info);
        void pullEvents();
        bool shouldClose();

        // 创建时窗口是隐藏的, 首帧渲染并 present 之后再调用 show()
        void show();
        bool isVisible() const { return m_visible; }

        // 最小化窗口 (GD 最小化按钮 / 任务栏)
        void minimize();
        // 恢复窗口
        void restore();

        GLFWwindow*        getWindow() const;

        // framebuffer 像素尺寸 (考虑 DPI 缩放)。
        // 最小化时返回 (0, 0), 调用方应跳过 swapchain 重建。
        void getFramebufferSize(int& width, int& height) const;

        // 窗口尺寸变化标志: 渲染层据此决定是否重建 swapchain。
        // 读取后调用 clearResized() 复位。
        bool isResized() const { return m_framebuffer_resized; }
        void clearResized() { m_framebuffer_resized = false; }

        // ---- 键盘状态 (供 WASD 相机移动) ----
        // 返回按键是否按下 (GLFW key code, 如 GLFW_KEY_W)
        bool isKeyDown(int key) const;
        // 返回按键是否刚被按下这一帧
        bool wasKeyPressed(int key) const;

        // 鼠标位置与按键 (供视角旋转)
        void getMousePosition(double& x, double& y) const;
        bool isMouseButtonDown(int button) const;
        // 鼠标Delta (每帧 pollEvents 后由 cursorPositionCallback 累积)
        void getMouseDelta(double& dx, double& dy) const;
        void clearMouseDelta();

        // ---- 文件拖放 ----
        // 把文件从资源管理器拖进窗口时, GLFW 回调收集路径到此队列。
        // 取走后队列清空 (事件只消费一次)。
        std::vector<std::string> consumeDroppedFiles();

        // 是否有待处理的拖放文件 (不消费)
        bool hasDroppedFiles() const { return !m_dropped_files.empty(); }

    private:
        GLFWwindow* m_window{nullptr};
        int m_width{0};
        int m_height{0};
        std::string m_title={"Coconut"};

        bool m_is_fullscreen{false};
        bool m_visible{false};

        // framebuffer 尺寸变化时置位 (由 GLFW 回调写入)
        bool m_framebuffer_resized{false};

        // 已拖入但尚未被消费的文件路径
        std::vector<std::string> m_dropped_files;

        // 键盘状态: 索引为 GLFW key code
        bool m_keys[GLFW_KEY_LAST + 1]{false};
        bool m_keys_pressed[GLFW_KEY_LAST + 1]{false};  // 本帧刚按下

        // 鼠标状态
        double m_mouse_x{0.0};
        double m_mouse_y{0.0};
        double m_mouse_dx{0.0};
        double m_mouse_dy{0.0};
        bool   m_mouse_buttons[GLFW_MOUSE_BUTTON_LAST + 1]{false};

    protected:
        static void windowCloseCallback(GLFWwindow* window){glfwSetWindowShouldClose(window,true);};
        static void framebufferSizeCallback(GLFWwindow* window, int width, int height);
        static void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods);
        static void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods);
        static void cursorPositionCallback(GLFWwindow* window, double xpos, double ypos);
        static void scrollCallback(GLFWwindow* window, double xoffset, double yoffset);
        static void dropCallback(GLFWwindow* window, int path_count, const char* paths[]);
    };
}
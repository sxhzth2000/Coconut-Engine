//
// InputSystem: 统一输入分发
//
// 核心问题:
//   ImGui 编辑器聚焦时 (正在输入文本、拖动滑杆), 场景不应响应 WASD/鼠标。
//   但 ImGui 的 WantCaptureXXX 只有在 ImGui::NewFrame() 之后才是当前帧的值,
//   因此必须在场景逻辑之前调用 NewFrame, 再由本系统做路由决策。
//
// 每帧流程:
//   pullEvents()                  GLFW 回调写入原始输入
//   -> ImGui NewFrame             (由 UIPass::beginFrame 完成)
//   -> InputSystem::update()      读取 WantCapture, 决定路由
//   -> 场景逻辑读取 InputSystem
//   -> UIPass::draw()             只绘制, 不再 NewFrame
//

#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "runtime/function/render/window_system.h"

namespace Coconut {

    // 输入路由目标
    enum class InputRoute : uint8_t {
        Scene = 0,  // 输入送往场景 (相机控制等)
        UI    = 1,  // 输入被 ImGui 捕获, 场景应忽略
    };

    class InputSystem {
    public:
        InputSystem() = default;
        ~InputSystem() = default;

        // 每帧在 ImGui NewFrame 之后、场景逻辑之前调用。
        // 读取 ImGui 的 WantCapture 状态, 更新路由。
        void update(WindowSystem* window_system);

        // ---- 路由状态 ----
        InputRoute keyboardRoute() const { return m_keyboard_route; }
        InputRoute mouseRoute() const { return m_mouse_route; }

        bool isKeyboardCapturedByUI() const { return m_keyboard_route == InputRoute::UI; }
        bool isMouseCapturedByUI() const { return m_mouse_route == InputRoute::UI; }

        // ---- 场景输入查询 (仅当路由到 Scene 时返回 true) ----
        bool isKeyDown(int key) const;
        bool wasKeyPressed(int key) const;
        bool isMouseButtonDown(int button) const;
        void getMouseDelta(double& dx, double& dy) const;

        // ---- UI 输入查询 (仅当路由到 UI 时返回 true) ----
        // 供需要读取原始输入的 UI 逻辑使用; 一般 UI 由 ImGui 内部处理。
        bool isUIKeyDown(int key) const;

        // ---- 事件分发扩展点 ----
        // 注册一个"场景输入消费者": 当输入路由到 Scene 时回调。
        // 返回消费者 id, 用于移除。
        uint32_t addSceneInputConsumer(std::function<void(InputSystem&)> consumer);
        void     removeSceneInputConsumer(uint32_t id);

        // 执行一次分发: 若键盘或鼠标路由到 Scene, 调用所有消费者。
        // 由渲染层在 update() 之后调用。
        void dispatchToScene();

    private:
        WindowSystem* m_window_system{nullptr};

        InputRoute m_keyboard_route{InputRoute::Scene};
        InputRoute m_mouse_route{InputRoute::Scene};

        struct Consumer {
            uint32_t                       id{0};
            std::function<void(InputSystem&)> callback;
        };
        std::vector<Consumer> m_consumers;
        uint32_t m_next_consumer_id{1};
    };

}  // namespace Coconut

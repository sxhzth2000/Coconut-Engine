//
// InputSystem 实现
//

#include "input_system.h"

#include <algorithm>

#include <imgui.h>

namespace Coconut {

    void InputSystem::update(WindowSystem* window_system) {
        m_window_system = window_system;

        // ImGui::NewFrame() 必须已在本函数之前调用, 否则 WantCapture 是上一帧的。
        // 这里再 defensively 检查 ImGui context 是否存在。
        const ImGuiIO* io = ImGui::GetCurrentContext() ? &ImGui::GetIO() : nullptr;

        // 键盘路由: ImGui 正在输入文本时, 场景不应响应键盘
        const bool want_keyboard = io && io->WantCaptureKeyboard;
        m_keyboard_route = want_keyboard ? InputRoute::UI : InputRoute::Scene;

        // 鼠标路由: ImGui 正在使用鼠标 (拖滑杆/点窗口) 时, 场景不应旋转视角
        const bool want_mouse = io && io->WantCaptureMouse;
        m_mouse_route = want_mouse ? InputRoute::UI : InputRoute::Scene;
    }

    bool InputSystem::isKeyDown(int key) const {
        if (isKeyboardCapturedByUI() || !m_window_system) {
            return false;
        }
        return m_window_system->isKeyDown(key);
    }

    bool InputSystem::wasKeyPressed(int key) const {
        if (isKeyboardCapturedByUI() || !m_window_system) {
            return false;
        }
        return m_window_system->wasKeyPressed(key);
    }

    bool InputSystem::isMouseButtonDown(int button) const {
        if (isMouseCapturedByUI() || !m_window_system) {
            return false;
        }
        return m_window_system->isMouseButtonDown(button);
    }

    void InputSystem::getMouseDelta(double& dx, double& dy) const {
        if (isMouseCapturedByUI() || !m_window_system) {
            dx = 0.0;
            dy = 0.0;
            return;
        }
        m_window_system->getMouseDelta(dx, dy);
    }

    bool InputSystem::isUIKeyDown(int key) const {
        if (!isKeyboardCapturedByUI() || !m_window_system) {
            return false;
        }
        return m_window_system->isKeyDown(key);
    }

    uint32_t InputSystem::addSceneInputConsumer(std::function<void(InputSystem&)> consumer) {
        const uint32_t id = m_next_consumer_id++;
        m_consumers.push_back(Consumer{id, std::move(consumer)});
        return id;
    }

    void InputSystem::removeSceneInputConsumer(uint32_t id) {
        m_consumers.erase(
            std::remove_if(m_consumers.begin(), m_consumers.end(),
                           [id](const Consumer& consumer) { return consumer.id == id; }),
            m_consumers.end());
    }

    void InputSystem::dispatchToScene() {
        if (m_consumers.empty()) {
            return;
        }

        // 键盘和鼠标都路由到 UI 时没有场景输入, 不分发
        if (isKeyboardCapturedByUI() && isMouseCapturedByUI()) {
            return;
        }

        for (auto& consumer : m_consumers) {
            if (consumer.callback) {
                consumer.callback(*this);
            }
        }
    }

}  // namespace Coconut

//
// CameraController 实现
//

#include "camera_controller.h"

#include <cmath>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "runtime/core/input/input_system.h"
#include "runtime/function/render/window_system.h"

namespace Coconut {

    void CameraController::update(InputSystem* input_system, RenderScene& render_scene,
                                  float delta_time) {
        if (!enabled || !input_system || delta_time <= 0.0f) {
            return;
        }

        const entt::entity camera_entity = render_scene.cameraEntity();
        if (camera_entity == entt::null) {
            return;
        }

        auto& registry = render_scene.registry();
        auto* transform = registry.try_get<TransformComponent>(camera_entity);
        auto* camera    = registry.try_get<CameraComponent>(camera_entity);
        if (!transform || !camera) {
            return;
        }

        // ---- 从 Transform::rotation 提取当前朝向 ----
        // rotation 是标准 XYZ 欧拉角 (弧度)。FPS 相机约定:
        //   rotation.x = pitch (俯仰), rotation.y = yaw (水平), rotation.z = roll
        float pitch = transform->rotation.x;
        float yaw   = transform->rotation.y;

        // ---- 鼠标旋转 ----
        double mouse_dx = 0.0, mouse_dy = 0.0;
        input_system->getMouseDelta(mouse_dx, mouse_dy);

        const bool allow_rotate =
            !rotate_on_mouse_button ||
            input_system->isMouseButtonDown(GLFW_MOUSE_BUTTON_LEFT);

        if (allow_rotate && (mouse_dx != 0.0 || mouse_dy != 0.0)) {
            // yaw 取负: forward.x = -sin(yaw), 鼠标右移应看向屏幕右(+X)
            yaw   -= static_cast<float>(mouse_dx) * camera->mouse_sensitivity;
            pitch -= static_cast<float>(mouse_dy) * camera->mouse_sensitivity;

            const float pitch_limit = glm::radians(89.0f);
            pitch = glm::clamp(pitch, -pitch_limit, pitch_limit);
        }

        // ---- 由 yaw/pitch 构造朝向向量 ----
        const float cos_pitch = std::cos(pitch);
        const float sin_pitch = std::sin(pitch);
        const float cos_yaw   = std::cos(yaw);
        const float sin_yaw   = std::sin(yaw);

        const glm::vec3 forward = glm::normalize(glm::vec3(
            -sin_yaw * cos_pitch,
            sin_pitch,
            -cos_yaw * cos_pitch));
        const glm::vec3 world_up(0.0f, 1.0f, 0.0f);
        const glm::vec3 right = glm::normalize(glm::cross(forward, world_up));

        // ---- WASD 平移 ----
        float speed = camera->move_speed;
        if (input_system->isKeyDown(GLFW_KEY_LEFT_SHIFT) ||
            input_system->isKeyDown(GLFW_KEY_RIGHT_SHIFT)) {
            speed *= camera->boost_multiplier;
        }

        const float fb =
            (input_system->isKeyDown(GLFW_KEY_W) ? 1.0f : 0.0f) -
            (input_system->isKeyDown(GLFW_KEY_S) ? 1.0f : 0.0f);
        const float lr =
            (input_system->isKeyDown(GLFW_KEY_D) ? 1.0f : 0.0f) -
            (input_system->isKeyDown(GLFW_KEY_A) ? 1.0f : 0.0f);

        const glm::vec3 move = forward * fb + right * lr;
        if (glm::length(move) > 0.0f) {
            transform->position += glm::normalize(move) * speed * delta_time;
        }

        // Q / E 升降
        if (input_system->isKeyDown(GLFW_KEY_E)) {
            transform->position.y += speed * delta_time;
        }
        if (input_system->isKeyDown(GLFW_KEY_Q)) {
            transform->position.y -= speed * delta_time;
        }

        // ---- 写回 rotation (Transform 仍是唯一数据源) ----
        transform->rotation.x = pitch;
        transform->rotation.y = yaw;
        // rotation.z (roll) 不由控制器修改
    }

}  // namespace Coconut

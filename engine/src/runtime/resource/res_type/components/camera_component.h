// 相机组件
#pragma once
#include "component_common.h"

namespace Coconut {
    // 相机不使用"飞行控制器"那套独立字段。
    // 位置与朝向完全由 TransformComponent 的标准 TRS 决定。
    // 本组件只放投影参数、控制参数与每帧计算结果。
    REFLECTION_TYPE(CameraComponent)
    STRUCT(CameraComponent, Fields)
    {
        REFLECTION_BODY(CameraComponent);
    public:
        float fov_degrees{45.0f};
        float near_plane{0.01f};
        float far_plane{100.0f};

        // CameraController 参数 (配置, 非状态)
        float move_speed{1.5f};
        float mouse_sensitivity{0.005f};
        float boost_multiplier{3.0f};

        // 每帧计算结果
        glm::vec3 computed_eye{0.0f};
        glm::mat4 view_matrix{1.0f};
        glm::mat4 projection_matrix{1.0f};
    };
}  // namespace Coconut

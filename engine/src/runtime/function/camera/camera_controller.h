//
// CameraController: 相机控制器
//
// 职责: 读取输入 (WASD / 鼠标), 修改相机实体的 TransformComponent。
//
// 设计要点:
//   - TransformComponent 是相机位置/旋转的唯一数据源, 本系统只修改它。
//   - Controller 本身不持有 position/yaw/pitch 等状态, 避免两套数据不同步。
//   - 参数 (速度/灵敏度) 放在 CameraComponent 里, 可在 ImGui 调整。
//

#pragma once

#include <cstdint>

#include "runtime/function/render/scene/render_scene.h"

namespace Coconut {

    class InputSystem;

    class CameraController {
    public:
        CameraController() = default;
        ~CameraController() = default;

        // 每帧更新: 读输入 -> 修改相机 Transform
        //   input_system : 输入系统 (已按 UI/Scene 路由)
        //   render_scene : 场景 (提供相机实体与其 Transform)
        //   delta_time   : 本帧时间 (秒)
        void update(InputSystem* input_system, RenderScene& render_scene, float delta_time);

        // 是否启用控制 (可在 UI 关闭, 让相机完全由 Transform 面板手动控制)
        bool enabled{true};
        // 鼠标旋转是否需要按住左键 (false = 始终响应鼠标移动)
        bool rotate_on_mouse_button{true};
    };

}  // namespace Coconut

// 变换组件 (TRS)
#pragma once
#include "component_common.h"

namespace Coconut {
    // 局部变换。世界矩阵由 TransformSystem 依据父子关系计算。
    REFLECTION_TYPE(TransformComponent)
    STRUCT(TransformComponent, Fields)
    {
        REFLECTION_BODY(TransformComponent);
    public:
        glm::vec3 position{0.0f};
        glm::vec3 rotation{0.0f};  // 欧拉角 (弧度), XYZ 顺序
        glm::vec3 scale{1.0f};
        glm::mat4 source_matrix{1.0f};
        bool      use_source_matrix{false};

        // 实现见 transform_component.cpp
        glm::mat4 localMatrix() const;
    };
}  // namespace Coconut

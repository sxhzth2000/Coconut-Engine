//
// 反射测试组件
//
// 目的: 直观验证 ImGui 组件面板确实是反射驱动的。
//
// 这个组件包含各种常见字段类型。它没有任何手写 UI 代码——
// 所有控件都由 ReflectionImGui 根据 FieldAccessor::getFieldTypeName()
// 自动选择。如果修改 components.h 中这个结构体的字段并重新生成反射,
// ImGui 面板会自动出现新控件, 无需改任何 UI 代码。
//
// 用法: 在 Scene Inspector 里选中带此组件的实体即可看到。
//

#pragma once
#include "component_common.h"

namespace Coconut {

    // 测试用枚举 (验证 enum -> Combo 的反射映射)
    enum class ReflectionTestMode : uint32_t {
        Alpha = 0,
        Beta  = 1,
        Gamma = 2,
    };

    REFLECTION_TYPE(ReflectionTestComponent)
    STRUCT(ReflectionTestComponent, Fields)
    {
        REFLECTION_BODY(ReflectionTestComponent);
    public:
        // float -> DragFloat
        float float_value{1.5f};
        // int -> DragInt
        int   int_value{42};
        // unsigned int -> DragInt (非负)
        uint32_t uint_value{7u};
        // bool -> Checkbox
        bool  bool_value{true};
        // std::string -> InputText
        std::string text_value{"hello reflection"};
        // glm::vec2/3/4 -> DragFloat2/3/4
        glm::vec2 vec2_value{1.0f, 2.0f};
        glm::vec3 vec3_value{1.0f, 2.0f, 3.0f};
        glm::vec4 vec4_value{1.0f, 2.0f, 3.0f, 4.0f};
        // enum -> Combo (ReflectionImGui 中专门处理 ReflectionTestMode)
        ReflectionTestMode mode{ReflectionTestMode::Alpha};
        // double -> DragFloat (float 中转)
        double double_value{3.14159};
    };

}  // namespace Coconut

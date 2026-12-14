//
// ReflectionImGui: 反射驱动的 ImGui 控件渲染
//
// 根据 FieldAccessor 的字段类型名自动选择 ImGui 控件:
//   float/int/uint  -> DragFloat / DragInt
//   bool            -> Checkbox
//   std::string     -> InputText
//   glm::vec2/3/4   -> DragFloat2/3/4
//   其它            -> 只读文本
//

#pragma once

#include <functional>

#include <imgui.h>

#include "runtime/core/meta/reflection/reflection.h"

namespace Coconut {

    class ReflectionImGui {
    public:
        // 渲染 TypeMeta 的所有字段 (可折叠标题)
        //   type_name     : 反射类型名 (如 "TransformComponent")
        //   instance      : 对象指针
        //   label         : UI 标题
        //   default_open  : 是否默认展开
        //   extra_content : 可选, 在字段列表之后追加的自定义 UI (仍在同一折叠面板内)
        //   skip_suffix   : 可选, 跳过以该后缀结尾的字段 (由自定义 UI 接管显示)
        // 返回 true 表示至少渲染了一个字段
        static bool drawFields(const char* type_name, void* instance, const char* label,
                               bool default_open = true,
                               const std::function<void()>& extra_content = {},
                               const char* skip_suffix = nullptr);

        // 渲染单个字段 (不含折叠标题), 供自定义布局使用
        static bool drawField(Reflection::FieldAccessor& field, void* instance);

        // 把类型名映射到简短 UI 标签 (去掉 "glm::" 前缀等)
        static const char* shortTypeName(const char* type_name);
    };

}  // namespace Coconut

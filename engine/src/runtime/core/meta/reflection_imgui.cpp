//
// ReflectionImGui 实现
//

#include "reflection_imgui.h"

#include <climits>
#include <cstdio>
#include <cstring>
#include <string>

#include <glm/glm.hpp>

#include "runtime/core/meta/reflection_imgui.h"

namespace Coconut {

    const char* ReflectionImGui::shortTypeName(const char* type_name) {
        if (type_name == nullptr) {
            return "unknown";
        }
        // 去掉常见前缀让 UI 更简洁
        if (std::strncmp(type_name, "glm::", 5) == 0) {
            return type_name + 5;
        }
        if (std::strncmp(type_name, "std::", 5) == 0) {
            return type_name + 5;
        }
        return type_name;
    }

    bool ReflectionImGui::drawField(Reflection::FieldAccessor& field, void* instance) {
        const char* type_name = field.getFieldTypeName();
        const char* field_name = field.getFieldName();
        if (type_name == nullptr || field_name == nullptr) {
            return false;
        }

        void* value = field.get(instance);
        if (value == nullptr) {
            return false;
        }

        const std::string type(type_name);
        const std::string label = field_name;

        // ---- 基础类型 ----
        if (type == "float") {
            return ImGui::DragFloat(label.c_str(), static_cast<float*>(value), 0.01f);
        }
        if (type == "double") {
            // ImGui 没有 DragDouble, 用 float 中转显示
            float v = static_cast<float>(*static_cast<double*>(value));
            if (ImGui::DragFloat(label.c_str(), &v, 0.01f)) {
                *static_cast<double*>(value) = v;
                return true;
            }
            return false;
        }
        if (type == "int" || type == "int32_t") {
            return ImGui::DragInt(label.c_str(), static_cast<int*>(value));
        }
        if (type == "unsigned int" || type == "uint32_t") {
            // unsigned int 用 DragInt 中转 (范围限制非负)
            int v = static_cast<int>(*static_cast<unsigned int*>(value));
            if (ImGui::DragInt(label.c_str(), &v, 1, 0, INT32_MAX)) {
                *static_cast<unsigned int*>(value) = static_cast<unsigned int>(v < 0 ? 0 : v);
                return true;
            }
            return false;
        }
        if (type == "bool" || type == "bool ") {
            return ImGui::Checkbox(label.c_str(), static_cast<bool*>(value));
        }
        if (type == "std::string") {
            auto* str = static_cast<std::string*>(value);
            // 用足够大的 buffer; 场景属性名一般不长
            char buffer[256];
            std::snprintf(buffer, sizeof(buffer), "%s", str->c_str());
            if (ImGui::InputText(label.c_str(), buffer, sizeof(buffer))) {
                *str = buffer;
                return true;
            }
            return false;
        }

        // ---- glm 类型 ----
        if (type == "glm::vec2") {
            return ImGui::DragFloat2(label.c_str(), &static_cast<glm::vec2*>(value)->x, 0.01f);
        }
        if (type == "glm::vec3") {
            return ImGui::DragFloat3(label.c_str(), &static_cast<glm::vec3*>(value)->x, 0.01f);
        }
        if (type == "glm::vec4") {
            return ImGui::DragFloat4(label.c_str(), &static_cast<glm::vec4*>(value)->x, 0.01f);
        }
        if (type == "glm::mat4") {
            // 矩阵不适合直接编辑, 只读显示首列 (位置)
            const auto& m = *static_cast<glm::mat4*>(value);
            ImGui::TextDisabled("%s: [mat4] [%.2f, %.2f, %.2f]", label.c_str(),
                                m[3].x, m[3].y, m[3].z);
            return false;
        }

        // ---- enum (LightType 等) ----
        if (type.find("LightType") != std::string::npos) {
            // enum class 底层是 uint32_t, 用 int 中转
            int v = static_cast<int>(*static_cast<uint32_t*>(value));
            if (ImGui::Combo(label.c_str(), &v, "Directional\0Point\0")) {
                *static_cast<uint32_t*>(value) = static_cast<uint32_t>(v);
                return true;
            }
            return false;
        }

        // 几何来源枚举 (StaticMeshComponent)
        if (type.find("GeometrySource") != std::string::npos) {
            int v = static_cast<int>(*static_cast<uint32_t*>(value));
            if (ImGui::Combo(label.c_str(), &v, "Model\0Primitive\0")) {
                *static_cast<uint32_t*>(value) = static_cast<uint32_t>(v);
                return true;
            }
            return false;
        }

        // 反射测试枚举 (验证 enum -> Combo 映射)
        if (type.find("ReflectionTestMode") != std::string::npos) {
            int v = static_cast<int>(*static_cast<uint32_t*>(value));
            if (ImGui::Combo(label.c_str(), &v, "Alpha\0Beta\0Gamma\0")) {
                *static_cast<uint32_t*>(value) = static_cast<uint32_t>(v);
                return true;
            }
            return false;
        }

        // 刚体运动类型 (RigidBodyComponent)
        if (type.find("RigidBodyMotionType") != std::string::npos) {
            int v = static_cast<int>(*static_cast<uint32_t*>(value));
            if (ImGui::Combo(label.c_str(), &v, "Static\0Dynamic\0Kinematic\0")) {
                *static_cast<uint32_t*>(value) = static_cast<uint32_t>(v);
                return true;
            }
            return false;
        }

        // 刚体碰撞体形状 (RigidBodyComponent)
        if (type.find("RigidBodyShapeType") != std::string::npos) {
            int v = static_cast<int>(*static_cast<uint32_t*>(value));
            if (ImGui::Combo(label.c_str(), &v, "Box\0Sphere\0Capsule\0Cylinder\0")) {
                *static_cast<uint32_t*>(value) = static_cast<uint32_t>(v);
                return true;
            }
            return false;
        }

        // ---- 数组 / 容器 ----
        if (field.isArrayType()) {
            ImGui::TextDisabled("%s: [array]", label.c_str());
            return false;
        }

        // 其它: 只读显示类型名
        ImGui::TextDisabled("%s: %s (no editor)", label.c_str(), shortTypeName(type_name));
        return false;
    }

    bool ReflectionImGui::drawFields(const char* type_name, void* instance, const char* label,
                                     bool default_open, const std::function<void()>& extra_content,
                                     const char* skip_suffix) {
        auto meta = Reflection::TypeMeta::newMetaFromName(type_name);
        if (!meta.isValid()) {
            return false;
        }

        Reflection::FieldAccessor* fields = nullptr;
        const int count = meta.getFieldsList(fields);
        if (count <= 0 || fields == nullptr) {
            return false;
        }

        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_DefaultOpen;
        if (!default_open) {
            flags = ImGuiTreeNodeFlags_None;
        }

        const bool open = ImGui::CollapsingHeader(label, flags);
        if (open) {
            for (int i = 0; i < count; ++i) {
                // 跳过由自定义 UI 接管的字段 (例如材质的贴图路径)
                if (skip_suffix != nullptr && skip_suffix[0] != '\0') {
                    const char* fname = fields[i].getFieldName();
                    if (fname != nullptr) {
                        const size_t flen = std::strlen(fname);
                        const size_t slen = std::strlen(skip_suffix);
                        if (flen >= slen &&
                            std::strcmp(fname + flen - slen, skip_suffix) == 0) {
                            continue;
                        }
                    }
                }

                drawField(fields[i], instance);
            }

            // 面板内的额外内容 (例如材质的贴图槽 UI)
            if (extra_content) {
                extra_content();
            }
        }
        return true;
    }

}  // namespace Coconut

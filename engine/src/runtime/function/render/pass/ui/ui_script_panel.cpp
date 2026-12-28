//
// UIPass: Lua 脚本组件面板
//

#include "runtime/function/render/pass/ui_pass.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_vulkan.h>

#include "runtime/core/base/file_dialog.h"
#include "runtime/core/base/macro.h"
#include "runtime/core/meta/reflection_imgui.h"
#include "runtime/editor/scene_serializer.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/physics/physics_system.h"
#include "runtime/function/render/resource/render_resource.h"
#include "runtime/function/render/rhi/vulkan/vulkan_rhi.h"
#include "runtime/function/render/scene/render_scene.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/resource/primitives/primitive_mesh.h"

namespace Coconut {

    namespace {
        // "Create sample script" 写入的模板 (与 engine/assert/scripts/spin.lua 一致)
        const char* k_sample_lua_script = R"LUA(-- spin.lua: rotate this entity around the Y axis.
-- Lifecycle callbacks (all optional):
--   on_start(self)           called once after the script is loaded (or reloaded)
--   on_update(self, dt)      called every frame, dt in seconds
--   on_destroy(self)         called when the component/entity is removed

local speed = 1.6  -- radians per second

function on_start(self)
    log("spin.lua: start on '" .. self:get_name() .. "'")
end

function on_update(self, dt)
    local rx, ry, rz = self:get_rotation()
    self:set_rotation(rx, ry + speed * dt, rz)
end
)LUA";

        // 脚本路径是否存在 (与 LuaSystem 相同的查找顺序: 当前目录 -> engine/<path>)
        bool luaScriptFileExists(const std::string& path) {
            if (path.empty()) {
                return false;
            }
            std::error_code        ec;
            const std::filesystem::path p(path);
            if (p.is_absolute()) {
                return std::filesystem::is_regular_file(p, ec);
            }
            return std::filesystem::is_regular_file(p, ec) ||
                   std::filesystem::is_regular_file(std::filesystem::path("engine") / p, ec);
        }

    }  // namespace


    void UIPass::buildLuaScriptPanel(entt::entity entity) {
        if (!m_render_scene) {
            return;
        }

        auto& registry = m_render_scene->registry();
        LuaScriptComponent* comp = registry.try_get<LuaScriptComponent>(entity);
        if (!comp) {
            return;
        }

        if (!ImGui::CollapsingHeader("LuaScriptComponent",
                                     ImGuiTreeNodeFlags_DefaultOpen)) {
            // 折叠时面板不再提交 InputText: 清理编辑状态, 避免脚本一直停在"编辑路径中"
            if (comp->editing_path) {
                comp->editing_path     = false;
                comp->reload_requested = true;
            }
            return;
        }

        // ---- 脚本路径 ----
        char path_buf[256];
        std::snprintf(path_buf, sizeof(path_buf), "%s", comp->script_path.c_str());

        ImGui::SetNextItemWidth(-240.0f);
        if (ImGui::InputText("Script path", path_buf, sizeof(path_buf))) {
            comp->script_path = path_buf;
        }
        // 编辑中不让 LuaSystem 按中间路径反复重载; 结束编辑后再载入最终路径
        comp->editing_path = ImGui::IsItemActive();
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            comp->reload_requested = true;
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Lua 脚本路径 (相对工程根/可执行目录);\n"
                              "回车或失去焦点后重新加载脚本");
        }
        ImGui::SameLine();
        if (ImGui::Button("...##lua")) {
            const std::string picked =
                openFileDialog("打开 Lua 脚本", FileFilters::Lua(), "lua");
            if (!picked.empty()) {
                comp->script_path     = toProjectRelative(picked);
                comp->reload_requested = true;
                comp->editing_path     = false;
            }
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("浏览 Lua 脚本文件 (.lua)");
        }

        // ---- 开关 / 重载 ----
        ImGui::Checkbox("Enabled", &comp->enabled);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("取消勾选会调用 on_destroy 并停止执行; 重新勾选会再次执行 on_start");
        }
        ImGui::SameLine();
        ImGui::Checkbox("Auto reload", &comp->auto_reload);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("脚本文件保存后自动重新加载 (热重载)");
        }
        ImGui::SameLine();
        if (ImGui::Button("Reload")) {
            comp->reload_requested = true;
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("立即重新加载脚本 (重新调用 on_start)");
        }

        // ---- 文件不存在: 提示并提供创建示例脚本 ----
        if (!luaScriptFileExists(comp->script_path)) {
            ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.30f, 1.0f),
                               "Script file not found: %s", comp->script_path.c_str());
            if (ImGui::Button("Create sample script")) {
                std::error_code           ec;
                const std::filesystem::path target(comp->script_path);
                if (target.has_parent_path()) {
                    std::filesystem::create_directories(target.parent_path(), ec);
                }
                std::ofstream out(target, std::ios::binary | std::ios::trunc);
                if (out.is_open()) {
                    out << k_sample_lua_script;
                    out.close();
                    comp->reload_requested = true;
                    comp->editing_path     = false;
                    m_scene_status = "Created sample script: " + comp->script_path;
                } else {
                    m_scene_status = "Failed to create script: " + comp->script_path;
                }
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("在路径处写入一个绕 Y 轴旋转的示例脚本 (spin 演示)");
            }
        }

        // ---- 运行状态 / 错误信息 ----
        if (comp->running) {
            ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.55f, 1.0f), "Status: running");
        } else if (!comp->enabled) {
            ImGui::TextDisabled("Status: disabled");
        } else if (!comp->last_error.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "Status: error (stopped)");
        } else {
            ImGui::TextDisabled("Status: waiting to load");
        }

        if (!comp->last_error.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.45f, 0.40f, 1.0f));
            ImGui::TextWrapped("Error: %s", comp->last_error.c_str());
            ImGui::PopStyleColor();
        }

        // ---- API 提示 ----
        ImGui::SeparatorText("Script API");
        ImGui::TextDisabled("Callbacks: on_start / on_update / on_destroy");
        ImGui::TextDisabled("on_update(self, dt)  -- dt in seconds");
        ImGui::TextDisabled("self:get_name(), get_world_position(), is_valid()");
        ImGui::TextDisabled("self:get_position() / set_position(x, y, z)");
        ImGui::TextDisabled("self:get_rotation() / set_rotation(x, y, z) [rad]");
        ImGui::TextDisabled("self:get_rotation_degrees() / set_rotation_degrees()");
        ImGui::TextDisabled("self:get_scale() / set_scale(x, y, z)");
        ImGui::TextDisabled("log(...) / print(...), find_entity(name)");

        if (ImGui::Button("Remove Lua Script")) {
            registry.remove<LuaScriptComponent>(entity);
            m_scene_status = "Removed LuaScriptComponent";
            return;
        }
    }

}  // namespace Coconut

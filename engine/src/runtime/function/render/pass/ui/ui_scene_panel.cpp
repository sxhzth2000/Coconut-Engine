//
// UIPass: 场景工具栏 / 实体检视器 / 组件反射编辑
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

    // -------------------------------------------------------------------------
    // ECS 组件检视器
    //
    // 左侧实体列表 (支持名称过滤 + 只看透明材质), 右侧显示选中实体的
    // Transform / Mesh / Material / PBRMaterial / Visibility 组件属性。
    // -------------------------------------------------------------------------
    void UIPass::buildSceneInspector() {
        if (!m_render_scene) {
            return;
        }

        ImGui::SetNextWindowPos(ImVec2(432.0f, 16.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(560.0f, 520.0f), ImGuiCond_FirstUseEver);

        if (!ImGui::Begin("Scene Inspector (ECS)")) {
            ImGui::End();
            return;
        }

        auto& registry = m_render_scene->registry();

        // ---------------- 场景存取栏 ----------------
        buildSceneToolbar();

        ImGui::Separator();

        // 没有选中实体时, 默认选中第一个带骨骼的实体, 打开后即可看到骨骼/动画面板
        if (m_selected_entity == entt::null || !registry.valid(m_selected_entity)) {
            m_selected_entity = entt::null;
            auto skeleton_view = registry.view<SkeletonComponent>();
            for (auto [entity, skeleton] : skeleton_view.each()) {
                (void)skeleton;
                m_selected_entity = entity;
                break;
            }
        }

        // ---------------- 实体列表 ----------------
        ImGui::Text("Entities: %zu", registry.view<StaticMeshComponent>().size());
        ImGui::SameLine();
        ImGui::Checkbox("Transparent only", &m_filter_transparent_only);

        // 添加 / 复制 / 删除
        buildAddEntityMenu();

        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##filter", "filter by name...", m_entity_filter,
                                 IM_ARRAYSIZE(m_entity_filter));

        const std::string filter_lower = [&] {
            std::string s(m_entity_filter);
            std::transform(s.begin(), s.end(), s.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return s;
        }();

        ImGui::BeginChild("entity_list", ImVec2(200.0f, 0.0f), true);

        // 显示所有具名实体 (含相机/灯光等场景级实体)
        auto view = registry.view<NameComponent>();
        for (auto [entity, name] : view.each()) {
            // 透明过滤 (只对有网格的实体有意义)
            if (m_filter_transparent_only &&
                (!registry.all_of<TransparentTag>(entity) ||
                 !registry.all_of<StaticMeshComponent>(entity))) {
                continue;
            }

            // 名称过滤
            if (!filter_lower.empty()) {
                std::string name_lower = name.name;
                std::transform(name_lower.begin(), name_lower.end(), name_lower.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (name_lower.find(filter_lower) == std::string::npos) {
                    continue;
                }
            }

            const bool is_transparent = registry.all_of<TransparentTag>(entity);
            const bool selected = (m_selected_entity == entity);

            if (is_transparent) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.85f, 1.0f, 1.0f));
            }

            char label[160];
            std::snprintf(label, sizeof(label), "%s%s", name.name.c_str(),
                          is_transparent ? "  [T]" : "");

            if (ImGui::Selectable(label, selected)) {
                // 切换选中实体时, 结束上一个实体可能残留的"路径编辑中"状态并触发重载
                if (m_selected_entity != entt::null && m_selected_entity != entity) {
                    if (auto* prev = registry.try_get<LuaScriptComponent>(m_selected_entity)) {
                        if (prev->editing_path) {
                            prev->editing_path     = false;
                            prev->reload_requested = true;
                        }
                    }
                }
                m_selected_entity = entity;
            }

            if (is_transparent) {
                ImGui::PopStyleColor();
            }
        }

        ImGui::EndChild();

        // ---------------- 组件属性 ----------------
        ImGui::SameLine();
        ImGui::BeginChild("components", ImVec2(0.0f, 0.0f), true);

        if (m_selected_entity != entt::null && registry.valid(m_selected_entity)) {
            buildEntityComponents(m_selected_entity);
        } else {
            ImGui::TextDisabled("Select an entity to inspect its components.");
        }

        ImGui::EndChild();

        ImGui::End();
    }


    // -------------------------------------------------------------------------
    // 场景存取栏
    // -------------------------------------------------------------------------
    void UIPass::buildSceneToolbar() {
        if (!m_render_scene) {
            return;
        }

        ImGui::SeparatorText("Scene");

        ImGui::SetNextItemWidth(-230.0f);
        ImGui::InputText("##scene_path", m_scene_path, IM_ARRAYSIZE(m_scene_path));
        ImGui::SameLine();
        if (ImGui::Button("...##scene")) {
            const std::string picked = openFileDialog("打开场景", FileFilters::Scene(), "cscene");
            if (!picked.empty()) {
                std::snprintf(m_scene_path, sizeof(m_scene_path), "%s",
                              toProjectRelative(picked).c_str());
            }
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("浏览场景文件 (.cscene)");
        }

        ImGui::SameLine();
        if (ImGui::Button("Save")) {
            // 几何来源已记录在每个实体的 StaticMeshComponent 配方里,
            // 环境贴图设置也一起存盘。
            SceneEnvironmentSettings env;
            if (m_render_resource) {
                env.environment_map_path = m_render_resource->environmentMapPath();
                env.environment_intensity = m_render_resource->environmentIntensity();
                env.enabled = m_render_resource->hasEnvironmentMap();
            }
            if (SceneSerializer::save(*m_render_scene, m_scene_path, &env)) {
                m_scene_status = std::string("Saved: ") + m_scene_path;
            } else {
                m_scene_status = std::string("Save failed: ") + m_scene_path;
            }
        }

        ImGui::SameLine();
        if (ImGui::Button("Load")) {
            std::string error;
            SceneEnvironmentSettings env;

            // 1. 恢复所有实体/组件 (内部会 clear registry, 再按 JSON 重建)。
            //    包括每个几何实体的"来源配方" (StaticMeshComponent)。
            if (!SceneSerializer::load(m_scene_path, *m_render_scene, &error, &env)) {
                m_scene_status = std::string("Load failed: ") + error;
            } else {
                // 2. 只恢复 CPU 组件; GPU 几何重建不能在这里做 (命令已录制,
                //    此时销毁旧 buffer 会触发 VUID)。改为请求下一帧重建。
                m_render_resource->requestGeometryRebuild();

                // 3. 确保场景始终有相机/灯光 (旧场景文件或删过相机时兜底)。
                //    注意: load 末尾已恢复句柄, 这里只补缺失的。
                m_render_scene->ensureSceneEntities();

                // 4. 恢复环境贴图 (IBL)。
                //    贴图槽的重新加载已合并进 rebuildGeometryFromRecipes() 末尾,
                //    (几何重建在下一帧 tick 执行, 那时材质表已就绪)。
                if (m_render_resource) {
                    if (env.enabled && !env.environment_map_path.empty()) {
                        m_render_resource->loadEnvironmentMap(env.environment_map_path);
                        m_render_resource->setEnvironmentIntensity(env.environment_intensity);
                        std::snprintf(m_env_map_path, sizeof(m_env_map_path), "%s",
                                      env.environment_map_path.c_str());
                    }
                }

                m_selected_entity = entt::null;
                m_scene_status    = std::string("Loaded: ") + m_scene_path;
            }
        }

        // ---- 动态加载外部模型 ----
        ImGui::SeparatorText("Load Model (glTF / glb)");
        ImGui::SetNextItemWidth(-190.0f);
        ImGui::InputText("##model_path", m_model_path, IM_ARRAYSIZE(m_model_path));
        ImGui::SameLine();
        if (ImGui::Button("...##model")) {
            const std::string picked = openFileDialog("打开模型", FileFilters::Model(), "gltf");
            if (!picked.empty()) {
                std::snprintf(m_model_path, sizeof(m_model_path), "%s",
                              toProjectRelative(picked).c_str());
            }
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("浏览模型文件 (.gltf / .glb)");
        }
        ImGui::SameLine();
        if (ImGui::Button("Load Model")) {
            loadModel(m_model_path);
        }
        ImGui::TextDisabled("  支持拖放模型/图片/场景/EXR 到窗口, 或点 ... 浏览");

        if (!m_scene_status.empty()) {
            ImGui::TextDisabled("%s", m_scene_status.c_str());
        }
    }


    // -------------------------------------------------------------------------
    // 添加实体菜单
    //
    // 从场景已有的网格/材质中挑选, 新实体共享同一份顶点/索引缓冲,
    // 只增加一个 draw call, 不占额外显存。
    // -------------------------------------------------------------------------
    void UIPass::buildAddEntityMenu() {
        if (!m_render_scene) {
            return;
        }

        auto& registry = m_render_scene->registry();

        ImGui::SameLine();

        if (ImGui::Button("Add")) {
            ImGui::OpenPopup("add_entity_menu");
        }

        if (ImGui::BeginPopup("add_entity_menu")) {
            // ---- 场景实体 (相机 / 灯光) ----
            ImGui::TextDisabled("Scene entities:");

            if (m_render_scene->cameraEntity() == entt::null) {
                if (ImGui::Selectable("Camera")) {
                    m_render_scene->ensureSceneEntities();
                    m_scene_status = "Added camera";
                }
            } else {
                ImGui::TextDisabled("Camera (exists)");
            }

            if (m_render_scene->directionalLightEntity() == entt::null) {
                if (ImGui::Selectable("Directional light")) {
                    m_render_scene->ensureSceneEntities();
                    m_scene_status = "Added directional light";
                }
            } else {
                ImGui::TextDisabled("Directional light (exists)");
            }

            if (m_render_scene->pointLightEntity() == entt::null) {
                if (ImGui::Selectable("Point light")) {
                    m_render_scene->ensureSceneEntities();
                    m_scene_status = "Added point light";
                }
            } else {
                ImGui::TextDisabled("Point light (exists)");
            }

            if (m_render_scene->ambientLightEntity() == entt::null) {
                if (ImGui::Selectable("Ambient light")) {
                    m_render_scene->ensureSceneEntities();
                    m_scene_status = "Added ambient light";
                }
            } else {
                ImGui::TextDisabled("Ambient light (exists)");
            }

            ImGui::Separator();

            // ---- 内置图元 ----
            ImGui::TextDisabled("Add primitive:");

            struct PrimitiveEntry {
                GeometryType type;
                const char*  label;
            };

            const PrimitiveEntry primitives[] = {
                {GeometryType::Box, "Cube"},
                {GeometryType::Sphere, "Sphere"},
                {GeometryType::Plane, "Plane"},
                {GeometryType::Cylinder, "Cylinder"},
                {GeometryType::Capsule, "Capsule"},
            };

            for (const PrimitiveEntry& entry : primitives) {
                if (ImGui::Selectable(entry.label)) {
                    addPrimitiveEntity(entry.type);
                }
            }

            ImGui::Separator();

            // ---- 带骨骼的人物模型 (GPU 蒙皮演示) ----
            ImGui::TextDisabled("Skinned character:");
            if (ImGui::Selectable("Monster (骨骼怪兽, 17 段动画)")) {
                loadModel("assert/characters/Monster/Monster.glb");
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("加载 Quaternius Creep 怪兽 (55 关节, 17 段动画, GPU 蒙皮);\n"
                                  "选中后可在 Inspector 的 SkeletonComponent 中切换动画或修改关节局部 TRS");
            }

            ImGui::Separator();

            // ---- Lua 脚本演示 ----
            ImGui::TextDisabled("Scripting:");
            if (ImGui::Selectable("Lua Script Object (Cube + spin.lua)")) {
                const entt::entity previous = m_selected_entity;
                addPrimitiveEntity(GeometryType::Box);
                if (m_selected_entity != previous && m_selected_entity != entt::null &&
                    registry.valid(m_selected_entity)) {
                    LuaScriptComponent lua;
                    lua.script_path = "assert/scripts/spin.lua";
                    registry.emplace_or_replace<LuaScriptComponent>(m_selected_entity, lua);
                    if (auto* transform =
                            registry.try_get<TransformComponent>(m_selected_entity)) {
                        transform->position = glm::vec3(1.05f, -1.35f, 1.45f);
                    }
                    m_scene_status = "Added Lua script object (spin.lua)";
                }
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("添加一个立方体并挂上 LuaScriptComponent;\n"
                                  "assert/scripts/spin.lua 每帧绕 Y 轴旋转它");
            }

            ImGui::Separator();

            // ---- 复制已有网格 ----
            ImGui::TextDisabled("Duplicate an existing mesh:");

            auto view = registry.view<NameComponent, StaticMeshComponent>();
            int  index = 0;

            for (auto [entity, name, sm] : view.each()) {
                (void)sm;

                ImGui::PushID(index++);
                if (ImGui::Selectable(name.name.c_str())) {
                    const entt::entity created = m_render_scene->duplicateEntity(entity);
                    if (created != entt::null) {
                        m_selected_entity = created;
                        m_scene_status    = "Duplicated: " + name.name;
                    }
                }
                ImGui::PopID();
            }

            ImGui::Separator();

            if (ImGui::Selectable("Empty entity")) {
                const entt::entity created = m_render_scene->createEntity("NewEntity");
                m_selected_entity = created;
                m_scene_status    = "Created empty entity";
            }

            // 反射测试实体: 挂上 ReflectionTestComponent,
            // 用于直观验证 ImGui 控件是反射自动生成的
            if (ImGui::Selectable("Reflection Test (反射测试)")) {
                const entt::entity created = m_render_scene->createEntity("ReflectionTest");
                m_render_scene->registry().emplace<ReflectionTestComponent>(created);
                m_selected_entity = created;
                m_scene_status    = "Created reflection test entity";
            }

            ImGui::EndPopup();
        }

        // 删除 / 复制当前选中
        const bool has_selection =
            m_selected_entity != entt::null && registry.valid(m_selected_entity);

        ImGui::SameLine();
        ImGui::BeginDisabled(!has_selection);
        if (ImGui::Button("Duplicate")) {
            const entt::entity created = m_render_scene->duplicateEntity(m_selected_entity);
            if (created != entt::null) {
                m_selected_entity = created;
                m_scene_status    = "Duplicated selection";
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Remove")) {
            m_render_scene->removeEntity(m_selected_entity);
            m_selected_entity = entt::null;
            m_scene_status    = "Removed entity";
        }
        ImGui::EndDisabled();
    }


    void UIPass::buildEntityComponents(entt::entity entity) {
        if (!m_render_scene) {
            return;
        }

        auto& registry = m_render_scene->registry();

        // 每个实体的折叠状态独立
        ImGui::PushID(static_cast<int>(static_cast<uint32_t>(entity)));

        // ---- 反射驱动: 自动遍历所有已注册组件的字段 ----
        // 组件类型已在 precompile.json 登记并由 meta_parser 生成反射代码。
        // 添加新组件字段时, 只要重新生成, ImGui 会自动显示, 无需改这里。
        drawReflectiveComponent(registry, entity, "NameComponent", true);
        drawReflectiveComponent(registry, entity, "TransformComponent", true);
        drawReflectiveComponent(registry, entity, "CameraComponent", true);
        drawReflectiveComponent(registry, entity, "LightComponent", true);
        drawReflectiveComponent(registry, entity, "AmbientLightComponent", false);
        // StaticMeshComponent 面板内嵌所有 submesh (每个含材质编辑)
        drawReflectiveComponent(registry, entity, "StaticMeshComponent", false);

        // 骨骼组件 (手写面板: 关节树 + 局部 TRS 编辑)
        if (registry.all_of<SkeletonComponent>(entity)) {
            buildSkeletonPanel(entity);
        }

        // Lua 脚本组件 (手写面板: 路径 / 状态 / 热重载)
        if (registry.all_of<LuaScriptComponent>(entity)) {
            buildLuaScriptPanel(entity);
        } else {
            if (ImGui::Button("Add Lua Script")) {
                registry.emplace<LuaScriptComponent>(entity);
                m_scene_status = "Added LuaScriptComponent (assert/scripts/spin.lua)";
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("挂上 LuaScriptComponent, 由 LuaSystem 每帧执行 on_update(self, dt)");
            }
        }

        // 刚体组件: 反射驱动编辑 + 挂载/移除按钮
        drawReflectiveComponent(registry, entity, "RigidBodyComponent", true);
        if (registry.all_of<StaticMeshComponent>(entity)) {
            if (registry.all_of<RigidBodyComponent>(entity)) {
                if (ImGui::Button("Remove RigidBody")) {
                    registry.remove<RigidBodyComponent>(entity);
                    m_scene_status = "Removed RigidBodyComponent";
                }
            } else {
                if (ImGui::Button("Add RigidBody")) {
                    attachRigidBodyComponent(entity);
                }
            }
        }

        drawReflectiveComponent(registry, entity, "VisibilityComponent", true);
        // 反射 UI 可视化验证: 此组件的字段完全由反射驱动显示, 无手写控件
        drawReflectiveComponent(registry, entity, "ReflectionTestComponent", true);

        ImGui::TextDisabled("entity id: %u", static_cast<uint32_t>(entity));
        ImGui::PopID();
    }

    void UIPass::drawReflectiveComponent(entt::registry& registry, entt::entity entity,
                                         const char* component_type, bool default_open) {
        // 用组件名 -> 指针的映射找到实例, 再交给反射系统渲染字段
        if (std::strcmp(component_type, "NameComponent") == 0) {
            if (auto* p = registry.try_get<NameComponent>(entity)) {
                ReflectionImGui::drawFields(component_type, p, component_type, default_open);
            }
        } else if (std::strcmp(component_type, "TransformComponent") == 0) {
            if (auto* p = registry.try_get<TransformComponent>(entity)) {
                ReflectionImGui::drawFields(component_type, p, component_type, default_open);
            }
        } else if (std::strcmp(component_type, "CameraComponent") == 0) {
            if (auto* p = registry.try_get<CameraComponent>(entity)) {
                ReflectionImGui::drawFields(component_type, p, component_type, default_open);
            }
        } else if (std::strcmp(component_type, "LightComponent") == 0) {
            if (auto* p = registry.try_get<LightComponent>(entity)) {
                ReflectionImGui::drawFields(component_type, p, component_type, default_open);
            }
        } else if (std::strcmp(component_type, "AmbientLightComponent") == 0) {
            if (auto* p = registry.try_get<AmbientLightComponent>(entity)) {
                ReflectionImGui::drawFields(component_type, p, component_type, default_open);
            }
        } else if (std::strcmp(component_type, "VisibilityComponent") == 0) {
            if (auto* p = registry.try_get<VisibilityComponent>(entity)) {
                ReflectionImGui::drawFields(component_type, p, component_type, default_open);
            }
        } else if (std::strcmp(component_type, "StaticMeshComponent") == 0) {
            if (auto* p = registry.try_get<StaticMeshComponent>(entity)) {
                // 反射显示配方字段, 面板内追加 submesh 列表 (每个含可编辑材质)
                ReflectionImGui::drawFields(component_type, p, component_type, default_open,
                                            [this, entity]() { buildSubMeshList(entity); });
            }
        } else if (std::strcmp(component_type, "ReflectionTestComponent") == 0) {
            if (auto* p = registry.try_get<ReflectionTestComponent>(entity)) {
                ReflectionImGui::drawFields(component_type, p, component_type, default_open);
            }
        } else if (std::strcmp(component_type, "RigidBodyComponent") == 0) {
            if (auto* p = registry.try_get<RigidBodyComponent>(entity)) {
                ReflectionImGui::drawFields(component_type, p, component_type, default_open);
            }
        }
    }

}  // namespace Coconut

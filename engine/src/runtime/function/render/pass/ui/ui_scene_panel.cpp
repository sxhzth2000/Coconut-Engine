//
// UIPass: 场景检视器 (实体列表 / 工具栏 / 组件反射编辑)
//

#include "runtime/function/render/pass/ui_pass.h"
#include "runtime/function/render/pass/ui/ui_internal.h"

#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

#include <imgui.h>

#include "runtime/core/meta/reflection_imgui.h"
#include "runtime/function/render/scene/render_scene.h"

namespace Coconut {

    namespace {
        // 反射驱动绘制: 组件存在则交给 ReflectionImGui 生成折叠面板与字段控件
        template <typename T>
        void drawReflectiveComponent(entt::registry& registry, entt::entity entity,
                                     const char* type_name, bool default_open) {
            if (auto* component = registry.try_get<T>(entity)) {
                ReflectionImGui::drawFields(type_name, component, type_name, default_open);
            }
        }
    }  // namespace


    // -------------------------------------------------------------------------
    // 场景检视器
    //
    // 工具栏 (Add / Duplicate / Remove) + 实体列表 (名称过滤 + 只看透明材质),
    // 右侧显示选中实体的组件属性 (反射驱动 + 手写的骨骼 / 脚本 / 刚体面板)。
    // -------------------------------------------------------------------------
    void UIPass::buildSceneInspector() {
        if (!m_render_scene) {
            return;
        }

        ImGui::SetNextWindowPos(ImVec2(432.0f, 16.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(560.0f, 520.0f), ImGuiCond_FirstUseEver);

        if (!ImGui::Begin(ui_window::k_scene)) {
            ImGui::End();
            return;
        }

        auto& registry = m_render_scene->registry();

        // 选中的实体可能已被删除 / 随场景重载失效: 清空选择, 不做隐式选中
        if (m_selected_entity != entt::null && !registry.valid(m_selected_entity)) {
            m_selected_entity = entt::null;
        }

        // ---------------- 工具栏 ----------------
        buildEntityToolbar();

        // ---------------- 列表过滤 ----------------
        ImGui::Text("Entities: %zu", registry.view<NameComponent>().size());
        ImGui::SameLine();
        ImGui::Checkbox("Transparent only", &m_filter_transparent_only);

        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##filter", "filter by name...", m_entity_filter,
                                 IM_ARRAYSIZE(m_entity_filter));

        const std::string filter_lower = ui_detail::toLower(m_entity_filter);

        // ---------------- 实体列表 ----------------
        // 同模型 (同 source_path) 的实体归为一组: 组头是列表里最先出现的那个实体
        // ("原来的"), 其余缩进挂在它下面。只是显示层分组, 每个实体仍然独立存在,
        // 各自保留 TransformComponent, 选中任意子项都能单独编辑矩阵。
        // 渲染层由 groupOpaqueDrawCalls 按同网格+同材质合并成 instanced draw, 与显示无关。
        ImGui::BeginChild("entity_list", ImVec2(200.0f, 0.0f), true);

        auto group_key_of = [&](entt::entity entity) -> std::string {
            const auto* sm = registry.try_get<StaticMeshComponent>(entity);
            if (sm && sm->source == GeometrySource::Model && !sm->source_path.empty()) {
                return "model:" + sm->source_path;
            }
            return {};  // 图元 / 场景级实体不分组
        };

        struct EntityGroup {
            entt::entity              head{entt::null};
            std::vector<entt::entity> children;
        };
        std::vector<EntityGroup>             groups;
        std::unordered_map<std::string, size_t> group_index;

        for (auto [entity, name] : registry.view<NameComponent>().each()) {
            // 透明过滤: 只保留带网格的透明实体
            if (m_filter_transparent_only &&
                !registry.all_of<TransparentTag, StaticMeshComponent>(entity)) {
                continue;
            }
            if (!ui_detail::containsIgnoreCase(name.name, filter_lower)) {
                continue;
            }

            const std::string key = group_key_of(entity);
            if (key.empty()) {
                EntityGroup group;
                group.head = entity;
                groups.push_back(std::move(group));
                continue;
            }
            auto it = group_index.find(key);
            if (it == group_index.end()) {
                group_index.emplace(key, groups.size());
                EntityGroup group;
                group.head = entity;
                groups.push_back(std::move(group));
            } else {
                groups[it->second].children.push_back(entity);
            }
        }

        // 组内按显式绘制顺序 (SceneOrderComponent) 排序, 让最早创建的那个实体
        // (通常是"原来的"那个) 当组头, 其余副本才挂在它下面。
        auto order_of = [&](entt::entity entity) -> uint32_t {
            const auto* order = registry.try_get<SceneOrderComponent>(entity);
            return order ? order->order : static_cast<uint32_t>(entity);
        };
        for (EntityGroup& group : groups) {
            if (group.children.empty()) {
                continue;
            }
            std::vector<entt::entity> all;
            all.reserve(group.children.size() + 1);
            all.push_back(group.head);
            all.insert(all.end(), group.children.begin(), group.children.end());
            std::stable_sort(all.begin(), all.end(), [&](entt::entity a, entt::entity b) {
                return order_of(a) < order_of(b);
            });
            group.head = all.front();
            group.children.assign(all.begin() + 1, all.end());
        }

        auto draw_entity_row = [&](entt::entity entity, const char* prefix,
                                   const char* suffix, const char* tooltip) {
            const auto& name = registry.get<NameComponent>(entity);
            const bool is_transparent = registry.all_of<TransparentTag>(entity);
            const bool selected = (m_selected_entity == entity);

            if (is_transparent) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.85f, 1.0f, 1.0f));
            }

            char label[160];
            std::snprintf(label, sizeof(label), "%s%s%s%s", prefix, name.name.c_str(),
                          is_transparent ? "  [T]" : "", suffix);

            if (ImGui::Selectable(label, selected)) {
                selectEntity(entity);
            }
            if (tooltip && ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", tooltip);
            }

            if (is_transparent) {
                ImGui::PopStyleColor();
            }
        };

        for (const EntityGroup& group : groups) {
            if (group.children.empty()) {
                draw_entity_row(group.head, "", "", nullptr);
                continue;
            }

            ImGui::PushID(static_cast<int>(static_cast<uint32_t>(group.head)));
            // 只画折叠箭头, 组头名称仍是可点的 Selectable (点名字选中, 点箭头折叠)
            const ImGuiTreeNodeFlags node_flags =
                ImGuiTreeNodeFlags_AllowOverlap | ImGuiTreeNodeFlags_DefaultOpen;
            const bool open = ImGui::TreeNodeEx("##instance_group", node_flags, "");
            ImGui::SameLine();

            char prefix[32];
            std::snprintf(prefix, sizeof(prefix), "[%zu] ", group.children.size() + 1);
            draw_entity_row(group.head, prefix, "",
                            "Same model: these entities are rendered as one instanced group.\n"
                            "Click any child to edit its own TransformComponent.");

            if (open) {
                const float indent = ImGui::GetTreeNodeToLabelSpacing();
                ImGui::Indent(indent);
                for (entt::entity child : group.children) {
                    const std::string child_tip =
                        registry.get<NameComponent>(child).name +
                        "\nClick to edit its own TransformComponent";
                    draw_entity_row(child, "", "", child_tip.c_str());
                }
                ImGui::Unindent(indent);
                ImGui::TreePop();
            }
            ImGui::PopID();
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


    void UIPass::selectEntity(entt::entity entity) {
        if (!m_render_scene) {
            return;
        }

        // 切换选中实体时, 结束上一个实体可能残留的"路径编辑中"状态并触发重载
        auto& registry = m_render_scene->registry();
        if (m_selected_entity != entt::null && m_selected_entity != entity &&
            registry.valid(m_selected_entity)) {
            if (auto* prev = registry.try_get<LuaScriptComponent>(m_selected_entity)) {
                if (prev->editing_path) {
                    prev->editing_path     = false;
                    prev->reload_requested = true;
                }
            }
        }

        m_selected_entity = entity;
    }


    // -------------------------------------------------------------------------
    // 实体工具栏: Add ▾ / Duplicate / Remove
    // -------------------------------------------------------------------------
    void UIPass::buildEntityToolbar() {
        if (!m_render_scene) {
            return;
        }

        auto& registry = m_render_scene->registry();

        if (ImGui::Button("Add")) {
            ImGui::OpenPopup("add_entity_menu");
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Add a scene entity, primitive, preset or duplicate");
        }

        buildAddEntityMenu();

        const bool has_selection =
            m_selected_entity != entt::null && registry.valid(m_selected_entity);

        ImGui::SameLine();
        ImGui::BeginDisabled(!has_selection);
        if (ImGui::Button("Duplicate")) {
            const entt::entity created = m_render_scene->duplicateEntity(m_selected_entity);
            if (created != entt::null) {
                selectEntity(created);
                m_scene_status = "Duplicated selection";
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Remove")) {
            m_render_scene->removeEntity(m_selected_entity);
            selectEntity(entt::null);
            m_scene_status = "Removed entity";
        }
        ImGui::EndDisabled();
    }


    // -------------------------------------------------------------------------
    // Add 弹出菜单内容
    //
    // 按类别分成子菜单: 场景实体 / 内置图元 / 预制体 / 复制已有网格,
    // 末尾是空实体与调试用实体。
    // -------------------------------------------------------------------------
    void UIPass::buildAddEntityMenu() {
        if (!m_render_scene) {
            return;
        }

        if (!ImGui::BeginPopup("add_entity_menu")) {
            return;
        }

        auto& registry = m_render_scene->registry();

        // ---- 场景实体 (相机 / 灯光) ----
        if (ImGui::BeginMenu("Scene entities")) {
            // ensureSceneEntities 会补齐所有缺失的相机/灯光, 已有的条目灰显
            const struct {
                const char* label;
                bool        exists;
            } entries[] = {
                {"Camera", m_render_scene->cameraEntity() != entt::null},
                {"Directional light", m_render_scene->directionalLightEntity() != entt::null},
                {"Point light", m_render_scene->pointLightEntity() != entt::null},
                {"Ambient light", m_render_scene->ambientLightEntity() != entt::null},
            };
            for (const auto& entry : entries) {
                if (ImGui::MenuItem(entry.label, nullptr, false, !entry.exists)) {
                    m_render_scene->ensureSceneEntities();
                    m_scene_status = std::string("Added scene entity: ") + entry.label;
                }
            }
            ImGui::EndMenu();
        }

        // ---- 内置图元 ----
        if (ImGui::BeginMenu("Primitives")) {
            const struct {
                GeometryType type;
                const char*  label;
            } primitives[] = {
                {GeometryType::Box, "Cube"},
                {GeometryType::Sphere, "Sphere"},
                {GeometryType::Plane, "Plane"},
                {GeometryType::Cylinder, "Cylinder"},
                {GeometryType::Capsule, "Capsule"},
            };
            for (const auto& entry : primitives) {
                if (ImGui::MenuItem(entry.label)) {
                    addPrimitiveEntity(entry.type);
                }
            }
            ImGui::EndMenu();
        }

        // ---- 预制体 (演示用: 蒙皮角色 / 带脚本的立方体) ----
        if (ImGui::BeginMenu("Presets")) {
            if (ImGui::MenuItem("Skinned character (Monster.glb)")) {
                loadModel("assert/characters/Monster/Monster.glb");
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("55 joints, 17 animation clips, GPU skinning;\n"
                                  "edit joints in the SkeletonComponent panel");
            }

            if (ImGui::MenuItem("Lua script object (Cube + spin.lua)")) {
                addPrimitiveEntity(GeometryType::Box);
                const entt::entity entity = m_selected_entity;
                if (entity != entt::null && registry.valid(entity)) {
                    LuaScriptComponent lua;
                    lua.script_path = "assert/scripts/spin.lua";
                    registry.emplace_or_replace<LuaScriptComponent>(entity, lua);
                    if (auto* transform = registry.try_get<TransformComponent>(entity)) {
                        transform->position = glm::vec3(1.05f, -1.35f, 1.45f);
                    }
                    m_scene_status = "Added Lua script object (spin.lua)";
                }
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Cube with a LuaScriptComponent;\n"
                                  "assert/scripts/spin.lua rotates it around Y every frame");
            }
            ImGui::EndMenu();
        }

        // ---- 复制已有网格 ----
        if (ImGui::BeginMenu("Duplicate existing")) {
            auto view = registry.view<NameComponent, StaticMeshComponent>();
            int  index = 0;
            for (auto [entity, name, sm] : view.each()) {
                (void)sm;
                ImGui::PushID(index++);
                if (ImGui::MenuItem(name.name.c_str())) {
                    const entt::entity created = m_render_scene->duplicateEntity(entity);
                    if (created != entt::null) {
                        selectEntity(created);
                        m_scene_status = "Duplicated: " + name.name;
                    }
                }
                ImGui::PopID();
            }
            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::MenuItem("Empty entity")) {
            const entt::entity created = m_render_scene->createEntity("NewEntity");
            selectEntity(created);
            m_scene_status = "Created empty entity";
        }

        // 反射 UI 验证实体: 字段完全由反射自动生成控件, 无手写代码
        if (ImGui::MenuItem("Reflection test entity (debug)")) {
            const entt::entity created = m_render_scene->createEntity("ReflectionTest");
            registry.emplace<ReflectionTestComponent>(created);
            selectEntity(created);
            m_scene_status = "Created reflection test entity";
        }

        ImGui::EndPopup();
    }


    // -------------------------------------------------------------------------
    // 单个实体的组件编辑区
    // -------------------------------------------------------------------------
    void UIPass::buildEntityComponents(entt::entity entity) {
        if (!m_render_scene) {
            return;
        }

        auto& registry = m_render_scene->registry();

        // 每个实体的折叠状态独立
        ImGui::PushID(static_cast<int>(static_cast<uint32_t>(entity)));

        // ---- 核心组件 (反射驱动) ----
        // 组件类型已在 precompile.json 登记并由 meta_parser 生成反射代码。
        // 添加新组件字段时, 只要重新生成, ImGui 会自动显示, 无需改这里。
        drawReflectiveComponent<NameComponent>(registry, entity, "NameComponent", true);
        drawReflectiveComponent<TransformComponent>(registry, entity, "TransformComponent", true);
        drawReflectiveComponent<CameraComponent>(registry, entity, "CameraComponent", true);
        drawReflectiveComponent<LightComponent>(registry, entity, "LightComponent", true);
        drawReflectiveComponent<AmbientLightComponent>(registry, entity, "AmbientLightComponent",
                                                       false);

        // ---- 网格 / 骨骼 ----
        // StaticMeshComponent: 反射显示配方字段, 面板内追加 submesh 列表 (每个含可编辑材质)
        if (auto* mesh = registry.try_get<StaticMeshComponent>(entity)) {
            ReflectionImGui::drawFields("StaticMeshComponent", mesh, "StaticMeshComponent", false,
                                        [this, entity]() { buildSubMeshList(entity); });
        }
        if (registry.all_of<SkeletonComponent>(entity)) {
            buildSkeletonPanel(entity);
        }

        // ---- 脚本 / 物理 ----
        if (registry.all_of<LuaScriptComponent>(entity)) {
            buildLuaScriptPanel(entity);
        } else {
            if (ImGui::Button("Add Lua Script")) {
                registry.emplace<LuaScriptComponent>(entity);
                m_scene_status = "Added LuaScriptComponent (assert/scripts/spin.lua)";
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Attach LuaScriptComponent; LuaSystem runs on_update(self, dt)");
            }
        }

        if (registry.all_of<RigidBodyComponent>(entity)) {
            drawReflectiveComponent<RigidBodyComponent>(registry, entity, "RigidBodyComponent", true);
            if (ImGui::Button("Remove RigidBody")) {
                registry.remove<RigidBodyComponent>(entity);
                m_scene_status = "Removed RigidBodyComponent";
            }
        } else if (registry.all_of<StaticMeshComponent>(entity)) {
            if (ImGui::Button("Add RigidBody")) {
                attachRigidBodyComponent(entity);
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Infer collider shape/size from the mesh recipe");
            }
        }

        // ---- 其它 ----
        drawReflectiveComponent<VisibilityComponent>(registry, entity, "VisibilityComponent", true);
        drawReflectiveComponent<ReflectionTestComponent>(registry, entity, "ReflectionTestComponent",
                                                         true);

        ImGui::TextDisabled("entity id: %u", static_cast<uint32_t>(entity));
        ImGui::PopID();
    }

}  // namespace Coconut

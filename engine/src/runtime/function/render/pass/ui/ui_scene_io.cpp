//
// UIPass: 场景/模型 IO 区 (主窗口 "Scene & Model") 与存取实现
//
// 场景加载的两个入口 (主窗口 Load 按钮 / 窗口拖放 .cscene) 原先各写了一份
// 相同的恢复流程, 统一收敛到 loadSceneFromPath(); 环境贴图同理收敛到 setEnvironmentMap()。
//

#include "runtime/function/render/pass/ui_pass.h"

#include <cstdio>
#include <string>

#include <imgui.h>

#include "runtime/core/base/file_dialog.h"
#include "runtime/editor/scene_serializer.h"
#include "runtime/function/render/resource/render_resource.h"
#include "runtime/function/render/scene/render_scene.h"

namespace Coconut {

    void UIPass::buildSceneIoSection() {
        if (!m_render_scene) {
            return;
        }

        // ---- 场景文件 (.cscene) ----
        ImGui::SeparatorText("Scene file (.cscene)");
        ImGui::SetNextItemWidth(-200.0f);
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
            ImGui::SetTooltip("Browse scene file (.cscene)");
        }
        ImGui::SameLine();
        if (ImGui::Button("Save")) {
            saveSceneToPath(m_scene_path);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Save entities, components and environment settings to .cscene");
        }
        ImGui::SameLine();
        if (ImGui::Button("Load")) {
            loadSceneFromPath(m_scene_path);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Replace the current scene with the .cscene file");
        }

        // ---- 外部模型 (glTF / glb) ----
        ImGui::SeparatorText("Model file (.gltf / .glb)");
        ImGui::SetNextItemWidth(-200.0f);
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
            ImGui::SetTooltip("Browse model file (.gltf / .glb)");
        }
        ImGui::SameLine();
        if (ImGui::Button("Load Model")) {
            loadModel(m_model_path);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Append the model to the scene as a new entity");
        }

        ImGui::TextDisabled("Drop a model / image / scene / EXR onto the window to load it.");
        if (!m_scene_status.empty()) {
            ImGui::TextWrapped("Status: %s", m_scene_status.c_str());
        }
    }


    bool UIPass::saveSceneToPath(const std::string& path) {
        if (!m_render_scene) {
            return false;
        }

        // 几何来源已记录在每个实体的 StaticMeshComponent 配方里,
        // 环境贴图设置也一起存盘。
        SceneEnvironmentSettings env;
        if (m_render_resource) {
            env.environment_map_path  = m_render_resource->environmentMapPath();
            env.environment_intensity = m_render_resource->environmentIntensity();
            env.enabled               = m_render_resource->hasEnvironmentMap();
        }

        const bool ok = SceneSerializer::save(*m_render_scene, path, &env);
        m_scene_status = (ok ? "Saved: " : "Save failed: ") + path;
        return ok;
    }


    bool UIPass::loadSceneFromPath(const std::string& path) {
        if (!m_render_scene) {
            return false;
        }

        std::snprintf(m_scene_path, sizeof(m_scene_path), "%s", path.c_str());

        // 1. 恢复所有实体/组件 (内部会 clear registry, 再按 JSON 重建)。
        //    包括每个几何实体的"来源配方" (StaticMeshComponent)。
        std::string error;
        SceneEnvironmentSettings env;
        if (!SceneSerializer::load(path, *m_render_scene, &error, &env)) {
            m_scene_status = "Load failed: " + error;
            return false;
        }

        // 2. 只恢复 CPU 组件; GPU 几何重建不能在这里做 (命令已录制,
        //    此时销毁旧 buffer 会触发 VUID)。改为请求下一帧重建。
        //    贴图槽的重新加载已合并进 rebuildGeometryFromRecipes() 末尾
        //    (几何重建在下一帧 tick 执行, 那时材质表已就绪)。
        if (m_render_resource) {
            m_render_resource->requestGeometryRebuild();

            // 3. 恢复环境贴图 (IBL)。
            if (env.enabled && !env.environment_map_path.empty()) {
                m_render_resource->loadEnvironmentMap(env.environment_map_path);
                m_render_resource->setEnvironmentIntensity(env.environment_intensity);
                std::snprintf(m_env_map_path, sizeof(m_env_map_path), "%s",
                              env.environment_map_path.c_str());
            }
        }

        // 4. 确保场景始终有相机/灯光 (旧场景文件或删过相机时兜底)。
        //    注意: load 末尾已恢复句柄, 这里只补缺失的。
        m_render_scene->ensureSceneEntities();

        selectEntity(entt::null);
        m_scene_status = "Loaded: " + path;
        return true;
    }


    bool UIPass::setEnvironmentMap(const std::string& path) {
        if (!m_render_resource) {
            return false;
        }

        if (!m_render_resource->loadEnvironmentMap(path)) {
            m_scene_status = "Failed to load env map: " + path;
            return false;
        }

        std::snprintf(m_env_map_path, sizeof(m_env_map_path), "%s", path.c_str());
        m_scene_status = "Loaded env map: " + path;
        return true;
    }

}  // namespace Coconut

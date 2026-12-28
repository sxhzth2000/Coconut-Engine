//
// UIPass: 主窗口 (统计 / 场景 IO / 渲染设置 / 透明材质 / 物理 / 时间 / 面板开关)
//

#include "runtime/function/render/pass/ui_pass.h"
#include "runtime/function/render/pass/ui/ui_internal.h"

#include <cstdio>
#include <string>

#include <imgui.h>

#include "runtime/core/base/file_dialog.h"
#include "runtime/function/render/resource/render_resource.h"

namespace Coconut {

    void UIPass::buildMainWindow(const UIRenderStats& stats, UIRenderSettings& settings) {
        ImGui::SetNextWindowPos(ImVec2(16.0f, 16.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(400.0f, 0.0f), ImGuiCond_FirstUseEver);
        ImGui::Begin(ui_window::k_main);

        // ---- 统计 ----
        if (ImGui::CollapsingHeader("Statistics", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Text("FPS: %.1f  (%.2f ms)", stats.fps, stats.frame_time_ms);
            ImGui::Text("Time: %.1f s", stats.total_time);
            ImGui::Text("Resolution: %u x %u", stats.width, stats.height);
            ImGui::Text("Draw calls: %u  (deferred %u / forward %u)", stats.draw_calls,
                        stats.draw_calls - stats.transparent_draw_calls,
                        stats.transparent_draw_calls);
            ImGui::Text("Vertices: %u   Triangles: %u", stats.vertex_count, stats.triangle_count);
            ImGui::Text("ECS entities: %u", stats.entity_count);
        }

        // ---- 场景 / 模型 IO (ui_scene_io.cpp) ----
        if (ImGui::CollapsingHeader("Scene & Model", ImGuiTreeNodeFlags_DefaultOpen)) {
            buildSceneIoSection();
        }

        // ---- 渲染设置 ----
        if (ImGui::CollapsingHeader("Render Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderFloat("Sun intensity", &settings.light_intensity, 0.0f, 10.0f, "%.2f");
            ImGui::DragFloat3("Sun direction", &settings.sun_direction.x, 0.01f, -1.0f, 1.0f, "%.2f");
            ImGui::SliderFloat("Ambient intensity", &settings.ambient_intensity, 0.0f, 1.0f, "%.2f");

            // ---- 环境贴图 (IBL) ----
            ImGui::SeparatorText("Environment Map (IBL)");
            ImGui::SetNextItemWidth(-200.0f);
            ImGui::InputText("##env_path", m_env_map_path, IM_ARRAYSIZE(m_env_map_path));
            ImGui::SameLine();
            if (ImGui::Button("...##env")) {
                const std::string picked =
                    openFileDialog("打开环境贴图", FileFilters::ImageOrHdr(), "exr");
                if (!picked.empty()) {
                    std::snprintf(m_env_map_path, sizeof(m_env_map_path), "%s",
                                  toProjectRelative(picked).c_str());
                }
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Browse HDR / EXR environment map");
            }
            ImGui::SameLine();
            if (ImGui::Button("Load##env")) {
                setEnvironmentMap(m_env_map_path);
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Load environment map (EXR / HDR, equirectangular)");
            }

            // 环境光强度 (直接作用于 shader 的 frame.light_color.w)
            float env_intensity = m_render_resource
                                      ? m_render_resource->environmentIntensity()
                                      : 1.0f;
            if (ImGui::SliderFloat("Env intensity", &env_intensity, 0.0f, 4.0f, "%.2f")) {
                if (m_render_resource) {
                    m_render_resource->setEnvironmentIntensity(env_intensity);
                }
            }

            const bool has_env = m_render_resource && m_render_resource->hasEnvironmentMap();
            ImGui::TextDisabled("  %s", has_env ? "environment map loaded (IBL active)"
                                                : "no environment map (constant ambient)");
        }

        // ---- 透明材质 ----
        if (ImGui::CollapsingHeader("Transparent Material")) {
            // 目标等效不透明度: 0 = 完全透明, 1 = 完全不透明
            ImGui::SliderFloat("Glass opacity", &settings.glass_opacity, 0.0f, 1.0f, "%.3f");
            ImGui::TextDisabled("  transmission %.1f%%   (0 = invisible, 1 = solid)",
                                (1.0f - settings.glass_opacity) * 100.0f);
            if (ImGui::Button("Reset glass opacity")) {
                settings.glass_opacity = 0.11f;
            }
        }

        // ---- 物理 ----
        if (ImGui::CollapsingHeader("Physics (Jolt)", ImGuiTreeNodeFlags_DefaultOpen)) {
            buildPhysicsSection();
        }

        // ---- 时间 ----
        if (ImGui::CollapsingHeader("Time")) {
            ImGui::SliderFloat("Frame rate limit", &settings.target_frame_rate, 0.0f, 240.0f, "%.0f");
            ImGui::TextDisabled("  0 = unlimited");
        }

        // ---- 面板开关 ----
        if (ImGui::CollapsingHeader("Panels", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Show scene inspector", &settings.show_scene_inspector);
            ImGui::Checkbox("Show assets", &settings.show_asset_panel);
            ImGui::Checkbox("ImGui demo", &settings.show_imgui_demo);
        }

        ImGui::TextDisabled("G-Buffer: normal | albedo | ARM + D32 depth");

        ImGui::End();
    }

}  // namespace Coconut

//
// UIPass: 资源系统面板
//

#include "runtime/function/render/pass/ui_pass.h"
#include "runtime/function/render/pass/ui/ui_internal.h"

#include <string>

#include <imgui.h>

#include "runtime/function/global/global_context.h"
#include "runtime/resource/asset_manager/asset_manager.h"

namespace Coconut {

    // -------------------------------------------------------------------------
    // 资源系统面板
    //
    // 展示 ResourceManager 的加载状态: 每个资源的耗时、引用计数、状态,
    // 并提供强制重载与热重载检查。
    // -------------------------------------------------------------------------
    void UIPass::buildAssetPanel() {
        auto asset_manager = g_runtime_global_context.m_resource_manager;
        if (!asset_manager) {
            return;
        }

        ImGui::SetNextWindowPos(ImVec2(432.0f, 552.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(560.0f, 280.0f), ImGuiCond_FirstUseEver);

        if (!ImGui::Begin(ui_window::k_assets)) {
            ImGui::End();
            return;
        }

        ImGui::Text("Total loads: %u", asset_manager->totalLoads());
        ImGui::Separator();

        const auto records = asset_manager->getAllRecords();

        if (records.empty()) {
            ImGui::TextDisabled("No assets loaded yet.");
            ImGui::End();
            return;
        }

        if (ImGui::BeginTable("assets", 4,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Asset");
            ImGui::TableSetupColumn("State");
            ImGui::TableSetupColumn("Time");
            ImGui::TableSetupColumn("Refs");
            ImGui::TableHeadersRow();

            for (const AssetRecord* record : records) {
                if (!record) {
                    continue;
                }

                ImGui::TableNextRow();

                // 资源名
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(record->source_path.c_str());

                // 状态
                ImGui::TableSetColumnIndex(1);
                switch (record->state) {
                    case AssetLoadState::Ready:
                        ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.5f, 1.0f), "Ready");
                        break;
                    case AssetLoadState::Loading:
                        ImGui::TextColored(ImVec4(0.9f, 0.8f, 0.3f, 1.0f), "Loading");
                        break;
                    case AssetLoadState::Failed:
                        ImGui::TextColored(ImVec4(0.9f, 0.35f, 0.35f, 1.0f), "Failed");
                        break;
                    default:
                        ImGui::TextDisabled("NotLoaded");
                        break;
                }

                // 耗时
                ImGui::TableSetColumnIndex(2);
                ImGui::Text("%.2f ms", record->load_time_ms);

                // 引用计数
                ImGui::TableSetColumnIndex(3);
                ImGui::Text("%u", record->ref_count);
            }

            ImGui::EndTable();
        }

        // 失败原因
        for (const AssetRecord* record : records) {
            if (record && record->state == AssetLoadState::Failed && !record->error.empty()) {
                ImGui::TextColored(ImVec4(0.9f, 0.35f, 0.35f, 1.0f), "%s: %s",
                                   record->source_path.c_str(), record->error.c_str());
            }
        }

        ImGui::Separator();

        // 操作按钮 + 最近一次热重载检查结果
        if (ImGui::Button("Check hot reload")) {
            const auto reloaded = asset_manager->checkHotReload();
            if (reloaded.empty()) {
                m_asset_status = "No source file changed";
            } else {
                m_asset_status = "Reloaded " + std::to_string(reloaded.size()) + " asset(s)";
            }
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(source .gltf changed -> reimport + reload)");
        if (!m_asset_status.empty()) {
            ImGui::TextDisabled("%s", m_asset_status.c_str());
        }

        ImGui::End();
    }

}  // namespace Coconut

//
// UIPass: 骨骼层级与关节姿态面板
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

    void UIPass::buildSkeletonPanel(entt::entity entity) {
        if (!m_render_scene) {
            return;
        }

        auto& registry = m_render_scene->registry();
        SkeletonComponent* skeleton = registry.try_get<SkeletonComponent>(entity);
        if (!skeleton) {
            return;
        }

        if (!ImGui::CollapsingHeader("SkeletonComponent (GPU Skinning)",
                                     ImGuiTreeNodeFlags_DefaultOpen)) {
            return;
        }

        ImGui::Text("name: %s | skin: %d | joints: %zu | animations: %zu",
                    skeleton->name.c_str(), skeleton->skin_index, skeleton->joints.size(),
                    skeleton->animations.size());
        ImGui::TextDisabled("Edit joint local T/R/S (rotation in degrees); changes apply live.");

        // ---- 动画播放 ----
        if (!skeleton->animations.empty()) {
            ImGui::SeparatorText("Animation");
            const int  clip_count = static_cast<int>(skeleton->animations.size());
            const bool has_clip =
                skeleton->current_animation >= 0 && skeleton->current_animation < clip_count;
            const char* preview =
                has_clip
                    ? skeleton->animations[static_cast<size_t>(skeleton->current_animation)]
                          .name.c_str()
                    : "(none)";
            ImGui::SetNextItemWidth(280.0f);
            if (ImGui::BeginCombo("Clip", preview)) {
                for (int i = 0; i < clip_count; ++i) {
                    const SkeletonAnimationClip& clip =
                        skeleton->animations[static_cast<size_t>(i)];
                    char label[192];
                    std::snprintf(label, sizeof(label), "%s  (%.2fs)", clip.name.c_str(),
                                  clip.duration);
                    ImGui::PushID(i);
                    const bool selected = (skeleton->current_animation == i);
                    if (ImGui::Selectable(label, selected)) {
                        playSkeletonAnimation(*skeleton, i, skeleton->loop);
                        m_scene_status = "Playing animation: " + clip.name;
                    }
                    if (selected) {
                        ImGui::SetItemDefaultFocus();
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }

            if (ImGui::Button(skeleton->playing ? "Pause" : "Play")) {
                if (!has_clip) {
                    playSkeletonAnimation(*skeleton, 0, skeleton->loop);
                } else {
                    skeleton->playing = !skeleton->playing;
                    if (skeleton->playing) {
                        applySkeletonAnimationAt(*skeleton, skeleton->current_time);
                    }
                }
            }
            ImGui::SameLine();
            ImGui::Checkbox("Loop", &skeleton->loop);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(120.0f);
            ImGui::DragFloat("Speed", &skeleton->playback_speed, 0.05f, 0.05f, 4.0f, "%.2fx");

            if (has_clip) {
                const SkeletonAnimationClip& clip =
                    skeleton->animations[static_cast<size_t>(skeleton->current_animation)];
                float time = skeleton->current_time;
                ImGui::SetNextItemWidth(280.0f);
                if (ImGui::SliderFloat("Time", &time, 0.0f,
                                       clip.duration > 0.0f ? clip.duration : 1.0f, "%.2fs")) {
                    skeleton->current_time = time;
                    applySkeletonAnimationAt(*skeleton, time);
                }
                ImGui::TextDisabled("clip %d/%d | %.2f / %.2f s | %s",
                                    skeleton->current_animation + 1, clip_count,
                                    skeleton->current_time, clip.duration,
                                    skeleton->playing ? "playing" : "paused");
            }
            ImGui::TextDisabled("Editing a joint's local TRS pauses playback.");
            ImGui::Separator();
        }

        if (ImGui::Button("Reset to bind pose")) {
            resetSkeletonToBindPose(*skeleton);
            m_scene_status = "Skeleton reset to bind pose";
        }
        ImGui::Separator();

        const int joint_count = static_cast<int>(skeleton->joints.size());
        std::vector<std::vector<int>> children(static_cast<size_t>(joint_count));
        std::vector<int> roots;
        for (int i = 0; i < joint_count; ++i) {
            const int parent = skeleton->joints[static_cast<size_t>(i)].parent;
            if (parent >= 0 && parent < joint_count && parent != i) {
                children[static_cast<size_t>(parent)].push_back(i);
            } else {
                roots.push_back(i);
            }
        }

        std::function<void(int)> draw_joint = [&](int index) {
            SkeletonPoseJoint& joint = skeleton->joints[static_cast<size_t>(index)];
            ImGui::PushID(index);

            // 名字的临时副本: 关节名来自组件, 避免后续修改 realloc 导致引用失效
            const bool default_open = (joint_count <= 24) || joint.parent < 0;
            ImGuiTreeNodeFlags node_flags = ImGuiTreeNodeFlags_OpenOnArrow;
            if (default_open) {
                node_flags |= ImGuiTreeNodeFlags_DefaultOpen;
            }
            const bool open = ImGui::TreeNodeEx(joint.name.c_str(), node_flags);
            if (open) {
                ImGui::TextDisabled("joint %d  parent %d  bind: T(%.3f, %.3f, %.3f) R(%.1f, %.1f, %.1f)",
                                    index, joint.parent,
                                    joint.bind_translation.x, joint.bind_translation.y,
                                    joint.bind_translation.z,
                                    joint.bind_rotation_degrees.x, joint.bind_rotation_degrees.y,
                                    joint.bind_rotation_degrees.z);

                bool changed = false;
                ImGui::SetNextItemWidth(240.0f);
                changed |= ImGui::DragFloat3("local translation", &joint.local_translation.x,
                                             0.005f, -100.0f, 100.0f, "%.3f");
                ImGui::SetNextItemWidth(240.0f);
                changed |= ImGui::DragFloat3("local rotation (deg)",
                                             &joint.local_rotation_degrees.x, 0.5f, -360.0f, 360.0f,
                                             "%.1f");
                ImGui::SetNextItemWidth(240.0f);
                changed |= ImGui::DragFloat3("local scale", &joint.local_scale.x, 0.01f, 0.01f,
                                             10.0f, "%.3f");

                if (ImGui::SmallButton("Reset joint to bind")) {
                    joint.local_translation      = joint.bind_translation;
                    joint.local_rotation_degrees = joint.bind_rotation_degrees;
                    joint.local_scale            = joint.bind_scale;
                    changed = true;
                }

                if (changed) {
                    // 手动改关节局部姿态时暂停动画, 否则下一帧会被动画采样覆盖
                    skeleton->playing = false;
                    // 立即重算, 面板里显示的蒙皮矩阵当帧即可更新
                    // (渲染管线每帧也会统一重算一次)
                    updateSkeletonPose(*skeleton);
                }

                if (ImGui::TreeNode("Matrices")) {
                    auto print_matrix = [](const glm::mat4& m) {
                        for (int r = 0; r < 4; ++r) {
                            ImGui::Text("% .4f % .4f % .4f % .4f",
                                        m[0][r], m[1][r], m[2][r], m[3][r]);
                        }
                    };
                    ImGui::TextUnformatted("world_matrix:");
                    print_matrix(joint.world_matrix);
                    ImGui::TextUnformatted("skin_matrix = world * inverse_bind:");
                    print_matrix(joint.skin_matrix);
                    ImGui::TreePop();
                }

                for (int child : children[static_cast<size_t>(index)]) {
                    draw_joint(child);
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        };

        for (int root : roots) {
            draw_joint(root);
        }
    }

}  // namespace Coconut

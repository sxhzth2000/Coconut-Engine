//
// UIPass: 物理控制面板与刚体组件挂载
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
    // 物理控制面板 (嵌入主窗口)
    // -------------------------------------------------------------------------
    void UIPass::buildPhysicsSection() {
        auto render_system = g_runtime_global_context.m_render_system;
        std::shared_ptr<PhysicsSystem> physics =
            render_system ? render_system->physicsSystem() : nullptr;

        if (!physics || !physics->isInitialized()) {
            ImGui::TextDisabled("Physics system unavailable");
            return;
        }

        bool enabled = physics->isEnabled();
        if (ImGui::Checkbox("Simulation enabled", &enabled)) {
            physics->setEnabled(enabled);
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(enabled);
        if (ImGui::Button("Step once")) {
            physics->requestSingleStep();
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("暂停状态下推进一个固定步长 (1/60 s)");
        }

        glm::vec3 gravity = physics->gravity();
        if (ImGui::DragFloat3("Gravity", &gravity.x, 0.05f, -50.0f, 50.0f, "%.2f")) {
            physics->setGravity(gravity);
        }

        ImGui::Text("Rigid bodies: %u", physics->bodyCount());

        if (ImGui::Button("Add falling cube")) {
            addPhysicsEntity(GeometryType::Box, true, glm::vec3(-0.45f, 1.1f, -0.45f));
        }
        ImGui::SameLine();
        if (ImGui::Button("Add falling sphere")) {
            addPhysicsEntity(GeometryType::Sphere, true, glm::vec3(0.45f, 1.3f, -0.45f));
        }
        ImGui::SameLine();
        if (ImGui::Button("Add ground")) {
            addPhysicsEntity(GeometryType::Plane, false, glm::vec3(0.0f, -0.5f, 0.0f));
        }
        ImGui::TextDisabled("  Inspector: select a mesh entity -> Add RigidBody");
    }


    // -------------------------------------------------------------------------
    // 添加一个带刚体的演示图元
    // -------------------------------------------------------------------------
    void UIPass::addPhysicsEntity(GeometryType type, bool dynamic, const glm::vec3& position) {
        if (!m_render_scene) {
            return;
        }

        RigidBodyComponent body;
        body.motion_type = dynamic ? RigidBodyMotionType::Dynamic
                                   : RigidBodyMotionType::Static;

        switch (type) {
            case GeometryType::Box:
                body.shape_type   = RigidBodyShapeType::Box;
                body.half_extents = glm::vec3(0.5f);
                body.mass         = 1.0f;
                break;
            case GeometryType::Sphere:
                body.shape_type = RigidBodyShapeType::Sphere;
                body.radius     = 0.5f;
                body.mass       = 1.0f;
                break;
            case GeometryType::Capsule:
                body.shape_type  = RigidBodyShapeType::Capsule;
                body.radius      = 0.3f;
                body.half_height = 0.7f;
                body.mass        = 1.0f;
                break;
            case GeometryType::Cylinder:
                body.shape_type  = RigidBodyShapeType::Cylinder;
                body.radius      = 0.4f;
                body.half_height = 0.5f;
                body.mass        = 1.0f;
                break;
            case GeometryType::Plane:
                // 平面网格是 2x2 的零厚度面片, 物理上用薄盒代替 (静态)。
                // 薄盒顶面要贴合平面网格 (位于实体本地 y=0), 所以碰撞体中心下移半高。
                body.shape_type      = RigidBodyShapeType::Box;
                body.half_extents    = glm::vec3(1.0f, 0.05f, 1.0f);
                body.collider_offset = glm::vec3(0.0f, -0.05f, 0.0f);
                body.friction        = 0.6f;
                body.restitution     = 0.0f;
                break;
        }

        addPrimitiveEntity(type, &body);

        // 覆盖默认生成位置 (用于错开多个演示物体)
        if (m_selected_entity != entt::null) {
            if (auto* transform =
                    m_render_scene->registry().try_get<TransformComponent>(m_selected_entity)) {
                transform->use_source_matrix = false;
                transform->position          = position;
            }
        }
    }


    // -------------------------------------------------------------------------
    // 根据 StaticMesh 配方推断并挂上 RigidBodyComponent
    // -------------------------------------------------------------------------
    void UIPass::attachRigidBodyComponent(entt::entity entity) {
        if (!m_render_scene) {
            return;
        }

        auto& registry = m_render_scene->registry();
        if (registry.all_of<RigidBodyComponent>(entity)) {
            return;
        }

        RigidBodyComponent body;  // 默认: Dynamic + Box 0.5

        const auto* static_mesh = registry.try_get<StaticMeshComponent>(entity);
        if (static_mesh != nullptr && static_mesh->source == GeometrySource::Primitive) {
            const auto type = static_cast<GeometryType>(static_mesh->primitive_type);
            switch (type) {
                case GeometryType::Box:
                    body.shape_type   = RigidBodyShapeType::Box;
                    body.half_extents = static_mesh->primitive_half_extents;
                    break;
                case GeometryType::Sphere:
                    body.shape_type = RigidBodyShapeType::Sphere;
                    body.radius     = static_mesh->primitive_radius;
                    break;
                case GeometryType::Capsule:
                    body.shape_type  = RigidBodyShapeType::Capsule;
                    body.radius      = static_mesh->primitive_radius;
                    body.half_height = static_mesh->primitive_half_height;
                    break;
                case GeometryType::Cylinder:
                    body.shape_type  = RigidBodyShapeType::Cylinder;
                    body.radius      = static_mesh->primitive_radius;
                    body.half_height = static_mesh->primitive_half_height;
                    break;
                case GeometryType::Plane:
                    body.motion_type  = RigidBodyMotionType::Static;
                    body.shape_type   = RigidBodyShapeType::Box;
                    body.half_extents = glm::vec3(static_mesh->primitive_half_extents.x, 0.05f,
                                                  static_mesh->primitive_half_extents.x);
                    // 薄盒顶面贴合平面网格 (网格本地 y=0): 碰撞体中心下移半高
                    body.collider_offset = glm::vec3(0.0f, -0.05f, 0.0f);
                    body.friction     = 0.6f;
                    body.restitution  = 0.0f;
                    break;
            }
        } else if (static_mesh != nullptr && static_mesh->source == GeometrySource::Model) {
            // 导入模型 (glTF/glb): 默认的 Box(0.5) 是以实体原点为中心的 1m 立方体,
            // 而模型原点常在底面/尺寸也小得多 -> 视觉网格悬空在碰撞体内部, 永远落不到地。
            // 这里用 CPU 镜像顶点 × submesh.local_transform 算实体本地 AABB,
            // 让 Box 尺寸匹配包围盒, 并用 collider_offset 把碰撞体中心移到包围盒中心。
            glm::vec3 bounds_min(0.0f), bounds_max(0.0f);
            const SkeletonComponent* skeleton = registry.try_get<SkeletonComponent>(entity);
            if (m_render_resource != nullptr &&
                m_render_resource->computeLocalBounds(*static_mesh, bounds_min, bounds_max,
                                                       skeleton)) {
                const glm::vec3 size = bounds_max - bounds_min;
                body.shape_type      = RigidBodyShapeType::Box;
                body.half_extents    = glm::max(size * 0.5f, glm::vec3(1.0e-3f));
                body.collider_offset = (bounds_min + bounds_max) * 0.5f;
                LOG_INFO("attachRigidBodyComponent: fitted Box half=({:.4f}, {:.4f}, {:.4f}) "
                         "offset=({:.4f}, {:.4f}, {:.4f})",
                         body.half_extents.x, body.half_extents.y, body.half_extents.z,
                         body.collider_offset.x, body.collider_offset.y, body.collider_offset.z);
            } else {
                LOG_WARN("attachRigidBodyComponent: cannot compute model bounds, "
                         "keeping default 1m box");
            }
        }

        registry.emplace<RigidBodyComponent>(entity, body);
        m_scene_status = "Added RigidBodyComponent";
    }

}  // namespace Coconut

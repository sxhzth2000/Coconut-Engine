//
// UIPass: 物理控制面板与刚体组件挂载
//

#include "runtime/function/render/pass/ui_pass.h"

#include <imgui.h>

#include "runtime/core/base/macro.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/physics/physics_system.h"
#include "runtime/function/render/resource/render_resource.h"
#include "runtime/function/render/scene/render_scene.h"

namespace Coconut {

    namespace {
        // 由内置图元类型构造刚体组件:
        //   recipe != nullptr : Inspector 挂刚体, 用实体配方里记录的实际尺寸
        //   recipe == nullptr : 物理面板演示按钮, 用图元默认尺寸
        RigidBodyComponent makePrimitiveRigidBody(GeometryType type,
                                                  const StaticMeshComponent* recipe) {
            RigidBodyComponent body;  // 默认 Dynamic + Box 0.5 + mass 1.0

            switch (type) {
                case GeometryType::Box:
                    body.shape_type   = RigidBodyShapeType::Box;
                    body.half_extents = recipe ? recipe->primitive_half_extents : glm::vec3(0.5f);
                    break;
                case GeometryType::Sphere:
                    body.shape_type = RigidBodyShapeType::Sphere;
                    body.radius     = recipe ? recipe->primitive_radius : 0.5f;
                    break;
                case GeometryType::Capsule:
                    body.shape_type  = RigidBodyShapeType::Capsule;
                    body.radius      = recipe ? recipe->primitive_radius : 0.3f;
                    body.half_height = recipe ? recipe->primitive_half_height : 0.7f;
                    break;
                case GeometryType::Cylinder:
                    body.shape_type  = RigidBodyShapeType::Cylinder;
                    body.radius      = recipe ? recipe->primitive_radius : 0.4f;
                    body.half_height = recipe ? recipe->primitive_half_height : 0.5f;
                    break;
                case GeometryType::Plane: {
                    // 平面网格是 2x2 的零厚度面片, 物理上用薄盒代替 (静态)。
                    // 薄盒顶面要贴合平面网格 (位于实体本地 y=0), 所以碰撞体中心下移半高。
                    const float half_x = recipe ? recipe->primitive_half_extents.x : 1.0f;
                    body.motion_type      = RigidBodyMotionType::Static;
                    body.shape_type       = RigidBodyShapeType::Box;
                    body.half_extents     = glm::vec3(half_x, 0.05f, half_x);
                    body.collider_offset  = glm::vec3(0.0f, -0.05f, 0.0f);
                    body.friction         = 0.6f;
                    body.restitution      = 0.0f;
                    break;
                }
            }
            return body;
        }
    }  // namespace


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
            ImGui::SetTooltip("Advance one fixed step (1/60 s) while paused");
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

        RigidBodyComponent body = makePrimitiveRigidBody(type, nullptr);
        if (type != GeometryType::Plane) {
            body.motion_type = dynamic ? RigidBodyMotionType::Dynamic : RigidBodyMotionType::Static;
        }

        // 位置由 addPrimitiveEntity 直接写入新实体的 Transform (避免生成后再覆盖)
        addPrimitiveEntity(type, &body, &position);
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
            body = makePrimitiveRigidBody(static_cast<GeometryType>(static_mesh->primitive_type),
                                          static_mesh);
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

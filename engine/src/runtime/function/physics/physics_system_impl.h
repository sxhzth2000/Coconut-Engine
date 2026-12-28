//
// physics_system_impl.h: PhysicsSystem::Impl 声明 (Jolt 对象与 ECS 同步状态)
//
// 定义见 physics_system_impl.cpp; 公共接口见 physics_system.h。
//

#pragma once

#include "physics_system.h"
#include "physics_jolt_helpers.h"

#include <unordered_map>

#include "runtime/function/render/scene/render_scene.h"
#include "runtime/resource/res_type/components/components.h"

namespace Coconut {
    using namespace physics_detail;

    struct PhysicsSystem::Impl {
        struct BodyRecord {
            JPH::BodyID        id;
            RigidBodyComponent config;
            glm::vec3          last_position{0.0f};
            glm::quat          last_rotation{1.0f, 0.0f, 0.0f, 0.0f};
            glm::vec3          last_scale{1.0f};
        };

        RenderScene* scene{nullptr};
        uint64_t     scene_generation{0};
        bool         initialized{false};
        bool         enabled{true};
        bool         single_step_requested{false};
        glm::vec3    gravity{0.0f, -9.81f, 0.0f};
        float        accumulator{0.0f};

        BroadPhaseLayerInterfaceImpl   broad_phase_layer_interface;
        ObjectVsBroadPhaseLayerFilterImpl object_vs_broad_phase_filter;
        ObjectLayerPairFilterImpl      object_layer_pair_filter;

        std::unique_ptr<JPH::TempAllocatorImpl> temp_allocator;
        std::unique_ptr<JPH::JobSystemThreadPool> job_system;
        std::unique_ptr<JPH::PhysicsSystem>     physics;

        std::unordered_map<entt::entity, BodyRecord> bodies;

        // ---- 创建 Jolt 刚体 ----
        JPH::BodyID createBody(const RigidBodyComponent& cfg, const glm::vec3& scale,
                               const JPH::RVec3& position, const JPH::Quat& rotation,
                               const JPH::Vec3& linear_velocity,
                               const JPH::Vec3& angular_velocity);

        void destroyBody(const JPH::BodyID& id);

        // ---- 新实体: 按 Transform 创建刚体 ----
        void createBodyForEntity(entt::entity entity, const RigidBodyComponent& cfg,
                                 const TransformComponent& transform);

        // ---- 已有实体: 更新属性 / 传送 / 驱动运动学刚体 ----
        void updateBody(BodyRecord& record, const RigidBodyComponent& cfg,
                        const TransformComponent& transform, float delta_time);

        // ---- ECS -> Jolt: 处理新增/删除/属性变化 ----
        void syncBeforeStep(float delta_time);

        // ---- Jolt -> ECS: 动态刚体写回 Transform ----
        void writebackDynamicBodies();

        // ---- 实际推进物理模拟 ----
        void stepSimulation(float delta_time);

        void removeAllBodies();
    };

}  // namespace Coconut

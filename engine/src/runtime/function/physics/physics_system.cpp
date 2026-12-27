//
// PhysicsSystem 实现 (Jolt Physics)
//

#include "physics_system.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <thread>
#include <unordered_map>

#include <entt/entt.hpp>
#include <glm/gtc/quaternion.hpp>

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/IssueReporting.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/EPhysicsUpdateError.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/render_scene.h"
#include "runtime/resource/res_type/components/components.h"

namespace Coconut {

    namespace {

        // ---------------------------------------------------------------------
        // 碰撞层: NON_MOVING (静态) / MOVING (动态 + 运动学)
        // 目前所有层互相碰撞; 独立分层的意义在于 broadphase 组织方式,
        // 以后要加"只碰地面/忽略某类物体"等规则时在此扩展。
        // ---------------------------------------------------------------------
        constexpr JPH::ObjectLayer k_object_layer_non_moving = 0;
        constexpr JPH::ObjectLayer k_object_layer_moving     = 1;
        constexpr JPH::uint        k_object_layer_count      = 2;
        constexpr JPH::uint        k_broad_phase_layer_count = 2;

        class BroadPhaseLayerInterfaceImpl final : public JPH::BroadPhaseLayerInterface {
        public:
            JPH::uint GetNumBroadPhaseLayers() const override {
                return k_broad_phase_layer_count;
            }

            JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer in_layer) const override {
                return JPH::BroadPhaseLayer(in_layer == k_object_layer_non_moving
                                                ? JPH::BroadPhaseLayer::Type(0)
                                                : JPH::BroadPhaseLayer::Type(1));
            }

#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
            const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer in_layer) const override {
                return static_cast<JPH::BroadPhaseLayer::Type>(in_layer) == 0 ? "NON_MOVING"
                                                                              : "MOVING";
            }
#endif
        };

        class ObjectVsBroadPhaseLayerFilterImpl final : public JPH::ObjectVsBroadPhaseLayerFilter {
        public:
            bool ShouldCollide(JPH::ObjectLayer, JPH::BroadPhaseLayer) const override {
                return true;
            }
        };

        class ObjectLayerPairFilterImpl final : public JPH::ObjectLayerPairFilter {
        public:
            bool ShouldCollide(JPH::ObjectLayer, JPH::ObjectLayer) const override {
                return true;
            }
        };

        // ---------------------------------------------------------------------
        // Jolt 全局状态 (每进程只注册一次)
        // ---------------------------------------------------------------------
        bool g_jolt_registered = false;

        void joltTrace(const char* fmt, ...) {
            char    buffer[1024];
            va_list args;
            va_start(args, fmt);
            std::vsnprintf(buffer, sizeof(buffer), fmt, args);
            va_end(args);
            LOG_WARN("Jolt: {}", std::string(buffer));
        }

#ifdef JPH_ENABLE_ASSERTS
        bool joltAssertFailed(const char* expression, const char* message, const char* file,
                              JPH::uint line) {
            // 只记录不中断: 返回 false 避免 JPH_BREAKPOINT
            LOG_WARN("Jolt assert failed: {} ({}) at {}:{}",
                     expression != nullptr ? expression : "",
                     message != nullptr ? message : "",
                     file != nullptr ? file : "", line);
            return false;
        }
#endif

        // ---------------------------------------------------------------------
        // 小工具
        // ---------------------------------------------------------------------
        JPH::EMotionType toJoltMotionType(RigidBodyMotionType in_type) {
            switch (in_type) {
                case RigidBodyMotionType::Static:    return JPH::EMotionType::Static;
                case RigidBodyMotionType::Kinematic: return JPH::EMotionType::Kinematic;
                case RigidBodyMotionType::Dynamic:
                default:                             return JPH::EMotionType::Dynamic;
            }
        }

        JPH::ObjectLayer toObjectLayer(RigidBodyMotionType in_type) {
            return in_type == RigidBodyMotionType::Static ? k_object_layer_non_moving
                                                          : k_object_layer_moving;
        }

        JPH::Vec3 toJoltVec3(const glm::vec3& in) {
            return JPH::Vec3(in.x, in.y, in.z);
        }

        template <typename JoltVec>
        glm::vec3 toGlmVec3(const JoltVec& in) {
            return glm::vec3(static_cast<float>(in.GetX()), static_cast<float>(in.GetY()),
                             static_cast<float>(in.GetZ()));
        }

        JPH::RVec3 toJoltRVec3(const glm::vec3& in) {
            return JPH::RVec3(in.x, in.y, in.z);
        }

        JPH::Quat toJoltQuat(const glm::quat& in) {
            return JPH::Quat(in.x, in.y, in.z, in.w);
        }

        glm::quat toGlmQuat(const JPH::Quat& in) {
            return glm::quat(in.GetW(), in.GetX(), in.GetY(), in.GetZ());
        }

        bool approxEqual(float a, float b, float eps = 1.0e-4f) {
            return std::abs(a - b) <= eps;
        }

        bool approxEqual(const glm::vec3& a, const glm::vec3& b, float eps = 1.0e-4f) {
            return approxEqual(a.x, b.x, eps) && approxEqual(a.y, b.y, eps) &&
                   approxEqual(a.z, b.z, eps);
        }

        // 四元数 q 与 -q 表示同一旋转; 用 |dot| 判断
        bool quatNearlyEqual(const glm::quat& a, const glm::quat& b, float min_dot = 0.99999f) {
            return std::abs(glm::dot(a, b)) >= min_dot;
        }

        // 重建刚体的条件: 几何/质量/阻尼/运动类型/缩放变化
        bool configNeedsRebuild(const RigidBodyComponent& old_cfg,
                                const RigidBodyComponent& new_cfg,
                                const glm::vec3& old_scale, const glm::vec3& new_scale) {
            if (old_cfg.motion_type != new_cfg.motion_type ||
                old_cfg.shape_type != new_cfg.shape_type) {
                return true;
            }
            if (!approxEqual(old_cfg.half_extents, new_cfg.half_extents) ||
                !approxEqual(old_cfg.collider_offset, new_cfg.collider_offset) ||
                !approxEqual(old_cfg.radius, new_cfg.radius) ||
                !approxEqual(old_cfg.half_height, new_cfg.half_height) ||
                !approxEqual(old_cfg.mass, new_cfg.mass) ||
                !approxEqual(old_cfg.linear_damping, new_cfg.linear_damping) ||
                !approxEqual(old_cfg.angular_damping, new_cfg.angular_damping) ||
                !approxEqual(old_scale, new_scale)) {
                return true;
            }
            return false;
        }

    }  // namespace

    // -------------------------------------------------------------------------
    // Impl: 所有 Jolt 对象与 ECS 同步状态
    // -------------------------------------------------------------------------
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
                               const JPH::Vec3& angular_velocity) {
            // 1. 形状 (尺寸 = 组件里的本地尺寸 × 实体缩放)
            const glm::vec3 abs_scale(std::max(std::abs(scale.x), 1.0e-4f),
                                      std::max(std::abs(scale.y), 1.0e-4f),
                                      std::max(std::abs(scale.z), 1.0e-4f));

            JPH::Ref<JPH::Shape> shape;
            switch (cfg.shape_type) {
                case RigidBodyShapeType::Box: {
                    const glm::vec3 half =
                        glm::max(cfg.half_extents * abs_scale, glm::vec3(1.0e-3f));
                    JPH::BoxShapeSettings settings(JPH::Vec3(half.x, half.y, half.z));
                    JPH::ShapeSettings::ShapeResult result = settings.Create();
                    if (result.HasError()) {
                        LOG_ERROR("PhysicsSystem: BoxShape create failed: {}",
                                  std::string(result.GetError().c_str()));
                        return JPH::BodyID();
                    }
                    shape = result.Get();
                    break;
                }
                case RigidBodyShapeType::Sphere: {
                    const float r = std::max(
                        cfg.radius * std::max({abs_scale.x, abs_scale.y, abs_scale.z}), 1.0e-3f);
                    JPH::SphereShapeSettings settings(r);
                    JPH::ShapeSettings::ShapeResult result = settings.Create();
                    if (result.HasError()) {
                        LOG_ERROR("PhysicsSystem: SphereShape create failed: {}",
                                  std::string(result.GetError().c_str()));
                        return JPH::BodyID();
                    }
                    shape = result.Get();
                    break;
                }
                case RigidBodyShapeType::Capsule: {
                    const float r =
                        std::max(cfg.radius * std::max(abs_scale.x, abs_scale.z), 1.0e-3f);
                    const float half_height = std::max(cfg.half_height * abs_scale.y, 0.0f);
                    JPH::CapsuleShapeSettings settings(half_height, r);
                    JPH::ShapeSettings::ShapeResult result = settings.Create();
                    if (result.HasError()) {
                        LOG_ERROR("PhysicsSystem: CapsuleShape create failed: {}",
                                  std::string(result.GetError().c_str()));
                        return JPH::BodyID();
                    }
                    shape = result.Get();
                    break;
                }
                case RigidBodyShapeType::Cylinder: {
                    const float r =
                        std::max(cfg.radius * std::max(abs_scale.x, abs_scale.z), 1.0e-3f);
                    const float half_height = std::max(cfg.half_height * abs_scale.y, 1.0e-3f);
                    JPH::CylinderShapeSettings settings(half_height, r);
                    JPH::ShapeSettings::ShapeResult result = settings.Create();
                    if (result.HasError()) {
                        LOG_ERROR("PhysicsSystem: CylinderShape create failed: {}",
                                  std::string(result.GetError().c_str()));
                        return JPH::BodyID();
                    }
                    shape = result.Get();
                    break;
                }
                default: {
                    LOG_WARN("PhysicsSystem: unknown shape type {}", static_cast<uint32_t>(cfg.shape_type));
                    return JPH::BodyID();
                }
            }

            if (shape.GetPtr() == nullptr) {
                return JPH::BodyID();
            }

            // 1b. 碰撞体中心偏移: 原点不在几何中心时 (导入模型 / 顶面贴合平面网格的地面),
            //     用 RotatedTranslatedShape 把基础形状平移到 collider_offset 处。
            //     刚体的 API 位置仍是实体原点 (Jolt Body::GetPosition 会自动扣掉形状质心偏移)。
            const glm::vec3 scaled_offset = cfg.collider_offset * abs_scale;
            if (glm::length(scaled_offset) > 1.0e-6f) {
                JPH::RotatedTranslatedShapeSettings offset_settings(
                    JPH::Vec3(scaled_offset.x, scaled_offset.y, scaled_offset.z),
                    JPH::Quat::sIdentity(), shape.GetPtr());
                JPH::ShapeSettings::ShapeResult offset_result = offset_settings.Create();
                if (offset_result.HasError()) {
                    LOG_ERROR("PhysicsSystem: offset shape create failed: {}",
                              std::string(offset_result.GetError().c_str()));
                    return JPH::BodyID();
                }
                shape = offset_result.Get();
            }

            // 2. 创建参数
            const JPH::EMotionType motion = toJoltMotionType(cfg.motion_type);
            JPH::BodyCreationSettings settings(shape.GetPtr(), position, rotation, motion,
                                               toObjectLayer(cfg.motion_type));
            settings.mFriction        = std::max(0.0f, cfg.friction);
            settings.mRestitution     = std::clamp(cfg.restitution, 0.0f, 1.0f);
            settings.mLinearDamping   = std::max(0.0f, cfg.linear_damping);
            settings.mAngularDamping  = std::max(0.0f, cfg.angular_damping);
            settings.mGravityFactor   = cfg.gravity_factor;
            settings.mLinearVelocity  = linear_velocity;
            settings.mAngularVelocity = angular_velocity;
            settings.mAllowSleeping   = true;

            if (motion == JPH::EMotionType::Dynamic && cfg.mass > 0.0f) {
                settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
                settings.mMassPropertiesOverride.mMass = cfg.mass;
            }

            // 3. 加入物理世界
            JPH::BodyInterface& body_interface = physics->GetBodyInterface();
            const JPH::EActivation activation =
                motion == JPH::EMotionType::Static ? JPH::EActivation::DontActivate
                                                   : JPH::EActivation::Activate;
            const JPH::BodyID id = body_interface.CreateAndAddBody(settings, activation);
            if (id.IsInvalid()) {
                LOG_ERROR("PhysicsSystem: CreateAndAddBody failed");
                return JPH::BodyID();
            }
            return id;
        }

        void destroyBody(const JPH::BodyID& id) {
            if (physics == nullptr || id.IsInvalid()) {
                return;
            }
            JPH::BodyInterface& body_interface = physics->GetBodyInterface();
            body_interface.RemoveBody(id);
            body_interface.DestroyBody(id);
        }

        // ---- 新实体: 按 Transform 创建刚体 ----
        void createBodyForEntity(entt::entity entity, const RigidBodyComponent& cfg,
                                 const TransformComponent& transform) {
            const glm::quat rotation = glm::quat(transform.rotation);
            const JPH::BodyID id = createBody(cfg, transform.scale,
                                              toJoltRVec3(transform.position),
                                              toJoltQuat(rotation),
                                              toJoltVec3(cfg.linear_velocity),
                                              toJoltVec3(cfg.angular_velocity));
            if (id.IsInvalid()) {
                return;
            }

            BodyRecord record;
            record.id            = id;
            record.config        = cfg;
            record.last_position = transform.position;
            record.last_rotation = rotation;
            record.last_scale    = transform.scale;
            bodies.emplace(entity, record);
        }

        // ---- 已有实体: 更新属性 / 传送 / 驱动运动学刚体 ----
        void updateBody(BodyRecord& record, const RigidBodyComponent& cfg,
                        const TransformComponent& transform, float delta_time) {
            const glm::quat rotation = glm::quat(transform.rotation);
            const JPH::RVec3 position = toJoltRVec3(transform.position);
            const JPH::Quat  jolt_rotation = toJoltQuat(rotation);

            // 1. 几何/质量/阻尼/运动类型/缩放变化 -> 重建刚体
            if (configNeedsRebuild(record.config, cfg, record.last_scale, transform.scale)) {
                const bool velocities_edited =
                    !approxEqual(cfg.linear_velocity, record.config.linear_velocity) ||
                    !approxEqual(cfg.angular_velocity, record.config.angular_velocity);

                // 尽量保留模拟中的速度 (只改质量/缩放时不重置速度)
                JPH::Vec3 linear_velocity  = toJoltVec3(cfg.linear_velocity);
                JPH::Vec3 angular_velocity = toJoltVec3(cfg.angular_velocity);
                if (!velocities_edited && record.config.motion_type == RigidBodyMotionType::Dynamic) {
                    const JPH::BodyInterface& const_interface = physics->GetBodyInterface();
                    linear_velocity  = const_interface.GetLinearVelocity(record.id);
                    angular_velocity = const_interface.GetAngularVelocity(record.id);
                }

                const JPH::BodyID new_id = createBody(cfg, transform.scale, position,
                                                      jolt_rotation, linear_velocity,
                                                      angular_velocity);
                if (new_id.IsInvalid()) {
                    // 保留旧刚体和旧配置, 下一帧继续尝试重建
                    LOG_WARN("PhysicsSystem: failed to rebuild body, keeping old one");
                    return;
                }

                destroyBody(record.id);
                record.id            = new_id;
                record.config        = cfg;
                record.last_position = transform.position;
                record.last_rotation = rotation;
                record.last_scale    = transform.scale;
                return;
            }

            // 2. 可以直接更新的运行参数
            JPH::BodyInterface& body_interface = physics->GetBodyInterface();
            if (!approxEqual(cfg.friction, record.config.friction)) {
                body_interface.SetFriction(record.id, std::max(0.0f, cfg.friction));
            }
            if (!approxEqual(cfg.restitution, record.config.restitution)) {
                body_interface.SetRestitution(record.id,
                                             std::clamp(cfg.restitution, 0.0f, 1.0f));
            }
            if (!approxEqual(cfg.gravity_factor, record.config.gravity_factor)) {
                body_interface.SetGravityFactor(record.id, cfg.gravity_factor);
            }
            if (!approxEqual(cfg.linear_velocity, record.config.linear_velocity)) {
                body_interface.SetLinearVelocity(record.id, toJoltVec3(cfg.linear_velocity));
            }
            if (!approxEqual(cfg.angular_velocity, record.config.angular_velocity)) {
                body_interface.SetAngularVelocity(record.id, toJoltVec3(cfg.angular_velocity));
            }

            // 3. Transform 同步
            const bool moved = !approxEqual(transform.position, record.last_position) ||
                               !quatNearlyEqual(rotation, record.last_rotation);

            if (cfg.motion_type == RigidBodyMotionType::Kinematic) {
                // 运动学刚体每帧把 ECS 目标告诉 Jolt, 由 Jolt 计算速度 (可推动动态物体)
                if (delta_time > 0.0f) {
                    body_interface.MoveKinematic(record.id, position, jolt_rotation, delta_time);
                } else {
                    body_interface.SetPositionAndRotation(record.id, position, jolt_rotation,
                                                          JPH::EActivation::Activate);
                }
            } else if (moved) {
                // 静态刚体: 直接移动
                // 动态刚体: UI 中改 Transform = 传送, 同时清零速度避免"保留旧速度飞出"
                body_interface.SetPositionAndRotation(record.id, position, jolt_rotation,
                                                      JPH::EActivation::Activate);
                if (cfg.motion_type == RigidBodyMotionType::Dynamic) {
                    body_interface.SetLinearVelocity(record.id, JPH::Vec3::sZero());
                    body_interface.SetAngularVelocity(record.id, JPH::Vec3::sZero());
                }
            }

            record.config        = cfg;
            record.last_position = transform.position;
            record.last_rotation = rotation;
            record.last_scale    = transform.scale;
        }

        // ---- ECS -> Jolt: 处理新增/删除/属性变化 ----
        void syncBeforeStep(float delta_time) {
            if (scene == nullptr || physics == nullptr) {
                return;
            }

            // 场景被整体清空/重新加载: 丢弃全部旧刚体映射
            // (EnTT clear 后实体句柄可能被复用, 不能仅靠 valid() 判断)
            if (scene->generation() != scene_generation) {
                removeAllBodies();
                scene_generation = scene->generation();
            }

            auto& registry = scene->registry();

            // 1. 实体被删除 / 组件被移除 -> 销毁对应刚体
            for (auto it = bodies.begin(); it != bodies.end();) {
                const entt::entity entity = it->first;
                if (!registry.valid(entity) || !registry.all_of<RigidBodyComponent>(entity)) {
                    destroyBody(it->second.id);
                    it = bodies.erase(it);
                } else {
                    ++it;
                }
            }

            // 2. 新增 / 更新
            auto view = registry.view<RigidBodyComponent>();
            for (auto [entity, cfg] : view.each()) {
                auto* transform = registry.try_get<TransformComponent>(entity);
                if (transform == nullptr) {
                    continue;
                }

                auto it = bodies.find(entity);
                if (it == bodies.end()) {
                    createBodyForEntity(entity, cfg, *transform);
                } else {
                    updateBody(it->second, cfg, *transform, delta_time);
                }
            }
        }

        // ---- Jolt -> ECS: 动态刚体写回 Transform ----
        void writebackDynamicBodies() {
            if (scene == nullptr || physics == nullptr) {
                return;
            }

            auto& registry = scene->registry();
            const JPH::BodyInterface& body_interface = physics->GetBodyInterface();

            for (auto& [entity, record] : bodies) {
                auto* cfg = registry.try_get<RigidBodyComponent>(entity);
                auto* transform = registry.try_get<TransformComponent>(entity);
                if (cfg == nullptr || transform == nullptr ||
                    cfg->motion_type != RigidBodyMotionType::Dynamic) {
                    continue;
                }

                JPH::RVec3 position;
                JPH::Quat  rotation;
                body_interface.GetPositionAndRotation(record.id, position, rotation);

                transform->position = toGlmVec3(position);
                transform->rotation = glm::eulerAngles(toGlmQuat(rotation));

                // 记录"物理刚写回 ECS"的值, 下一帧据此区分 UI 编辑 (传送)
                record.last_position = transform->position;
                record.last_rotation = glm::quat(transform->rotation);
                record.last_scale    = transform->scale;
            }
        }

        // ---- 实际推进物理模拟 ----
        void stepSimulation(float delta_time) {
            const JPH::EPhysicsUpdateError error =
                physics->Update(delta_time, 1, temp_allocator.get(), job_system.get());
            if (error != JPH::EPhysicsUpdateError::None) {
                LOG_WARN("PhysicsSystem: step reported error bits {}",
                         static_cast<uint32_t>(error));
            }
        }

        void removeAllBodies() {
            for (auto& [entity, record] : bodies) {
                (void)entity;
                destroyBody(record.id);
            }
            bodies.clear();
        }
    };

    // -------------------------------------------------------------------------
    // PhysicsSystem 公共接口
    // -------------------------------------------------------------------------
    PhysicsSystem::PhysicsSystem() : m_impl(std::make_unique<Impl>()) {}

    PhysicsSystem::~PhysicsSystem() {
        shutdown();
    }

    bool PhysicsSystem::initialize(RenderScene* scene) {
        if (m_impl->initialized) {
            return true;
        }
        if (scene == nullptr) {
            LOG_ERROR("PhysicsSystem::initialize: scene is null");
            return false;
        }

        // 1. 全局注册 (每进程一次)
        if (!g_jolt_registered) {
            JPH::RegisterDefaultAllocator();
            if (JPH::Factory::sInstance == nullptr) {
                JPH::Factory::sInstance = new JPH::Factory();
            }
            JPH::RegisterTypes();
            g_jolt_registered = true;
        }

        JPH::Trace = &joltTrace;
#ifdef JPH_ENABLE_ASSERTS
        JPH::AssertFailed = &joltAssertFailed;
#endif

        // 2. 分配器 / 线程池 / 物理系统
        m_impl->scene            = scene;
        m_impl->scene_generation = scene->generation();

        m_impl->temp_allocator = std::make_unique<JPH::TempAllocatorImpl>(16 * 1024 * 1024);

        const int hardware_threads =
            static_cast<int>(std::thread::hardware_concurrency());
        const int worker_threads = std::max(1, hardware_threads - 1);
        m_impl->job_system = std::make_unique<JPH::JobSystemThreadPool>(
            JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, worker_threads);

        m_impl->physics = std::make_unique<JPH::PhysicsSystem>();
        constexpr JPH::uint k_max_bodies            = 4096;
        constexpr JPH::uint k_max_body_pairs        = 4096;
        constexpr JPH::uint k_max_contact_constraints = 2048;
        m_impl->physics->Init(k_max_bodies, 0, k_max_body_pairs, k_max_contact_constraints,
                              m_impl->broad_phase_layer_interface,
                              m_impl->object_vs_broad_phase_filter,
                              m_impl->object_layer_pair_filter);
        m_impl->physics->SetGravity(toJoltVec3(m_impl->gravity));

        m_impl->accumulator = 0.0f;
        m_impl->single_step_requested = false;
        m_impl->initialized = true;

        LOG_INFO("PhysicsSystem initialized (Jolt {}.{}.{}, {} worker threads)",
                 JPH_VERSION_MAJOR, JPH_VERSION_MINOR, JPH_VERSION_PATCH, worker_threads);
        return true;
    }

    void PhysicsSystem::shutdown() {
        if (!m_impl || !m_impl->initialized) {
            return;
        }

        LOG_INFO("PhysicsSystem shutdown");

        m_impl->removeAllBodies();

        // 销毁顺序: 物理系统 -> 线程池 -> 临时分配器 -> 全局类型
        m_impl->physics.reset();
        m_impl->job_system.reset();
        m_impl->temp_allocator.reset();

        if (g_jolt_registered) {
            JPH::UnregisterTypes();
            delete JPH::Factory::sInstance;
            JPH::Factory::sInstance = nullptr;
            g_jolt_registered = false;
        }

        m_impl->initialized            = false;
        m_impl->single_step_requested  = false;
        m_impl->accumulator            = 0.0f;
        m_impl->scene                  = nullptr;
    }

    void PhysicsSystem::update(float delta_time) {
        if (!m_impl || !m_impl->initialized) {
            return;
        }

        if (delta_time < 0.0f) {
            delta_time = 0.0f;
        }

        // 1. 先同步 ECS 的变化 (创建/销毁/属性/传送)
        m_impl->syncBeforeStep(delta_time);

        // 2. 推进模拟
        if (m_impl->enabled) {
            m_impl->accumulator += delta_time;
            int steps = 0;
            while (m_impl->accumulator >= kFixedTimeStep && steps < kMaxSubSteps) {
                m_impl->stepSimulation(kFixedTimeStep);
                m_impl->accumulator -= kFixedTimeStep;
                ++steps;
            }
            // 掉帧严重时丢弃剩余累计时间, 避免"追帧"螺旋
            if (steps == kMaxSubSteps) {
                m_impl->accumulator = 0.0f;
            }
        } else {
            m_impl->accumulator = 0.0f;
            if (m_impl->single_step_requested) {
                m_impl->stepSimulation(kFixedTimeStep);
            }
            m_impl->single_step_requested = false;
        }

        // 3. 动态刚体 -> ECS Transform
        m_impl->writebackDynamicBodies();
    }

    bool PhysicsSystem::isInitialized() const {
        return m_impl && m_impl->initialized;
    }

    bool PhysicsSystem::isEnabled() const {
        return m_impl && m_impl->enabled;
    }

    void PhysicsSystem::setEnabled(bool enabled) {
        if (!m_impl) {
            return;
        }
        m_impl->enabled = enabled;
        if (!enabled) {
            m_impl->accumulator = 0.0f;
        }
    }

    glm::vec3 PhysicsSystem::gravity() const {
        return m_impl ? m_impl->gravity : glm::vec3(0.0f, -9.81f, 0.0f);
    }

    void PhysicsSystem::setGravity(const glm::vec3& gravity) {
        if (!m_impl) {
            return;
        }
        m_impl->gravity = gravity;
        if (m_impl->physics) {
            m_impl->physics->SetGravity(toJoltVec3(gravity));
        }
    }

    void PhysicsSystem::requestSingleStep() {
        if (m_impl) {
            m_impl->single_step_requested = true;
        }
    }

    uint32_t PhysicsSystem::bodyCount() const {
        return m_impl ? static_cast<uint32_t>(m_impl->bodies.size()) : 0u;
    }

}  // namespace Coconut

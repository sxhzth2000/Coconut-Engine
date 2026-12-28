//
// physics_system_impl.cpp: PhysicsSystem::Impl 实现 (Jolt 刚体创建与 ECS 同步)
//

#include "physics_system_impl.h"

#include <algorithm>

namespace Coconut {
    using namespace physics_detail;

        JPH::BodyID PhysicsSystem::Impl::createBody(const RigidBodyComponent& cfg, const glm::vec3& scale,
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

        void PhysicsSystem::Impl::destroyBody(const JPH::BodyID& id) {
            if (physics == nullptr || id.IsInvalid()) {
                return;
            }
            JPH::BodyInterface& body_interface = physics->GetBodyInterface();
            body_interface.RemoveBody(id);
            body_interface.DestroyBody(id);
        }

        void PhysicsSystem::Impl::createBodyForEntity(entt::entity entity, const RigidBodyComponent& cfg,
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

        void PhysicsSystem::Impl::updateBody(BodyRecord& record, const RigidBodyComponent& cfg,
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

        void PhysicsSystem::Impl::syncBeforeStep(float delta_time) {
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

        void PhysicsSystem::Impl::writebackDynamicBodies() {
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

        void PhysicsSystem::Impl::stepSimulation(float delta_time) {
            const JPH::EPhysicsUpdateError error =
                physics->Update(delta_time, 1, temp_allocator.get(), job_system.get());
            if (error != JPH::EPhysicsUpdateError::None) {
                LOG_WARN("PhysicsSystem: step reported error bits {}",
                         static_cast<uint32_t>(error));
            }
        }

        void PhysicsSystem::Impl::removeAllBodies() {
            for (auto& [entity, record] : bodies) {
                (void)entity;
                destroyBody(record.id);
            }
            bodies.clear();
        }


}  // namespace Coconut

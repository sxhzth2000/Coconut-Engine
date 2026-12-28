//
// physics_jolt_helpers.h: Jolt 物理层辅助类型与转换 (PhysicsSystem 内部使用)
//

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>

#include <glm/glm.hpp>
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
#include "runtime/resource/res_type/components/components.h"

namespace Coconut {
    namespace physics_detail {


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
        inline bool g_jolt_registered = false;

        inline void joltTrace(const char* fmt, ...) {
            char    buffer[1024];
            va_list args;
            va_start(args, fmt);
            std::vsnprintf(buffer, sizeof(buffer), fmt, args);
            va_end(args);
            LOG_WARN("Jolt: {}", std::string(buffer));
        }

#ifdef JPH_ENABLE_ASSERTS
        inline bool joltAssertFailed(const char* expression, const char* message, const char* file,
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
        inline JPH::EMotionType toJoltMotionType(RigidBodyMotionType in_type) {
            switch (in_type) {
                case RigidBodyMotionType::Static:    return JPH::EMotionType::Static;
                case RigidBodyMotionType::Kinematic: return JPH::EMotionType::Kinematic;
                case RigidBodyMotionType::Dynamic:
                default:                             return JPH::EMotionType::Dynamic;
            }
        }

        inline JPH::ObjectLayer toObjectLayer(RigidBodyMotionType in_type) {
            return in_type == RigidBodyMotionType::Static ? k_object_layer_non_moving
                                                          : k_object_layer_moving;
        }

        inline JPH::Vec3 toJoltVec3(const glm::vec3& in) {
            return JPH::Vec3(in.x, in.y, in.z);
        }

        template <typename JoltVec>
        inline glm::vec3 toGlmVec3(const JoltVec& in) {
            return glm::vec3(static_cast<float>(in.GetX()), static_cast<float>(in.GetY()),
                             static_cast<float>(in.GetZ()));
        }

        inline JPH::RVec3 toJoltRVec3(const glm::vec3& in) {
            return JPH::RVec3(in.x, in.y, in.z);
        }

        inline JPH::Quat toJoltQuat(const glm::quat& in) {
            return JPH::Quat(in.x, in.y, in.z, in.w);
        }

        inline glm::quat toGlmQuat(const JPH::Quat& in) {
            return glm::quat(in.GetW(), in.GetX(), in.GetY(), in.GetZ());
        }

        inline bool approxEqual(float a, float b, float eps = 1.0e-4f) {
            return std::abs(a - b) <= eps;
        }

        inline bool approxEqual(const glm::vec3& a, const glm::vec3& b, float eps = 1.0e-4f) {
            return approxEqual(a.x, b.x, eps) && approxEqual(a.y, b.y, eps) &&
                   approxEqual(a.z, b.z, eps);
        }

        // 四元数 q 与 -q 表示同一旋转; 用 |dot| 判断
        inline bool quatNearlyEqual(const glm::quat& a, const glm::quat& b, float min_dot = 0.99999f) {
            return std::abs(glm::dot(a, b)) >= min_dot;
        }

        // 重建刚体的条件: 几何/质量/阻尼/运动类型/缩放变化
        inline bool configNeedsRebuild(const RigidBodyComponent& old_cfg,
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

    }  // namespace physics_detail
}  // namespace Coconut

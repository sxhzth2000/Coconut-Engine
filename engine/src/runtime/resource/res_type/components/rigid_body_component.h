//
// 刚体组件 (简单物理系统)
//
// 挂在实体上后, PhysicsSystem 会为该实体创建一个 Jolt 刚体,
// 并在每帧把物理模拟结果写回 TransformComponent。
//
// 只放数据, 逻辑在 runtime/function/physics/physics_system.*
//

#pragma once
#include "component_common.h"

namespace Coconut {

    // 刚体运动类型
    enum class RigidBodyMotionType : uint32_t {
        Static    = 0,  // 静止 (地面/墙壁)
        Dynamic   = 1,  // 受力和碰撞影响
        Kinematic = 2,  // 由 Transform 驱动, 可推动动态物体
    };

    // 碰撞体形状 (尺寸单位 = 米, 与内置图元一致)
    enum class RigidBodyShapeType : uint32_t {
        Box      = 0,
        Sphere   = 1,
        Capsule  = 2,
        Cylinder = 3,
    };

    REFLECTION_TYPE(RigidBodyComponent)
    STRUCT(RigidBodyComponent, Fields)
    {
        REFLECTION_BODY(RigidBodyComponent);
    public:
        RigidBodyMotionType motion_type{RigidBodyMotionType::Dynamic};
        RigidBodyShapeType  shape_type{RigidBodyShapeType::Box};

        // Box: 半尺寸 (相对 collider_offset 中心)
        glm::vec3 half_extents{0.5f};
        // Sphere / Capsule / Cylinder: 半径
        float radius{0.5f};
        // Capsule / Cylinder: 圆柱段半高
        float half_height{0.5f};

        // 碰撞体中心相对实体原点的偏移 (本地空间, 跟随实体缩放)。
        // 用于原点不在几何中心的资产: 导入模型 (原点在底面) / 地面薄盒 (顶面贴合平面网格)。
        // 碰撞体自身的中心仍在偏移后的位置；物理刚体的原点/写出位置仍是实体原点。
        glm::vec3 collider_offset{0.0f};

        // 质量 (仅动态刚体使用)
        float mass{1.0f};

        // 摩擦 / 弹性 [0, 1]
        float friction{0.4f};
        float restitution{0.1f};

        // 阻尼 (>= 0)
        float linear_damping{0.05f};
        float angular_damping{0.05f};

        // 重力倍率 (0 = 不受重力)
        float gravity_factor{1.0f};

        // 初始速度; 运行时修改该值会重新应用到刚体
        glm::vec3 linear_velocity{0.0f};
        glm::vec3 angular_velocity{0.0f};
    };

}  // namespace Coconut

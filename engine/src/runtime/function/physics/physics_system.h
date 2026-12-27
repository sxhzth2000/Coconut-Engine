//
// PhysicsSystem: 简单物理系统 (基于 Jolt Physics)
//
// 职责:
//   - 管理 Jolt 的启动/关闭 (分配器、Factory、类型注册、JobSystem、PhysicsSystem)
//   - 把 ECS 中带 RigidBodyComponent 的实体同步为 Jolt 刚体
//   - 以固定步长 (60Hz) 推进模拟
//   - 把动态刚体的模拟结果写回 TransformComponent
//
// 设计要点:
//   - 所有 Jolt 类型都藏在 Impl 中, 头文件不依赖 Jolt。
//   - TransformComponent 仍然是场景的唯一变换数据源:
//       * 动态刚体: 每帧从 Jolt 写回 position/rotation
//       * 静态/运动学刚体: 每帧从 Transform 同步到 Jolt (可在 UI 中拖动)
//       * 在 UI 中修改动态刚体的 Transform 会被检测为"传送", 直接应用到刚体
//   - 实体/组件被删除或场景清空后, 下一次 update 自动销毁对应刚体。
//

#pragma once

#include <cstdint>
#include <memory>

#include <glm/glm.hpp>

namespace Coconut {

    class RenderScene;

    class PhysicsSystem {
    public:
        PhysicsSystem();
        ~PhysicsSystem();

        PhysicsSystem(const PhysicsSystem&)            = delete;
        PhysicsSystem& operator=(const PhysicsSystem&) = delete;

        // 初始化 Jolt 并把物理系统绑定到场景 (只保存指针, 不拥有场景)。
        // 失败 (如 Jolt 初始化异常) 返回 false。
        bool initialize(RenderScene* scene);

        // 关闭物理系统, 销毁全部刚体并释放 Jolt 全局状态。可重复调用。
        void shutdown();

        // 每帧调用一次。内部按固定步长累积并推进模拟, 然后回写动态刚体。
        // delta_time <= 0 时不推进模拟, 但仍会同步实体增删和 Transform。
        void update(float delta_time);

        bool isInitialized() const;
        bool isEnabled() const;
        void setEnabled(bool enabled);

        glm::vec3 gravity() const;
        void      setGravity(const glm::vec3& gravity);

        // 暂停状态下推进一次固定步长
        void requestSingleStep();

        // 当前已创建的刚体数量
        uint32_t bodyCount() const;

        // 固定步长与单帧最大子步数
        static constexpr float kFixedTimeStep = 1.0f / 60.0f;
        static constexpr int   kMaxSubSteps   = 4;

    private:
        struct Impl;
        std::unique_ptr<Impl> m_impl;
    };

}  // namespace Coconut

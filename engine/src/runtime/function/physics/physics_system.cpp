//
// PhysicsSystem 实现 (Jolt Physics)
//

#include "physics_system.h"
#include "physics_system_impl.h"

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

namespace Coconut {
    using namespace physics_detail;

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

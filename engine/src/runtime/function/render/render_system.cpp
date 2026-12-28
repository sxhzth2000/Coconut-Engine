//
// Created by TanHao on 2025/12/23.
//

#include "render_system.h"

#include <chrono>
#include <filesystem>
#include <thread>

#include "runtime/function/render/rhi/vulkan/vulkan_rhi.h"
#include "runtime/function/render/pipeline/render_pipeline.h"
#include "runtime/function/render/resource/render_resource.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/camera/camera_controller.h"
#include "runtime/function/physics/physics_system.h"
#include "runtime/function/script/lua_system.h"
#include "runtime/function/render/window_system.h"
#include "runtime/core/input/input_system.h"
#include "runtime/editor/scene_serializer.h"
#include "runtime/core/time/time_system.h"
#include "runtime/resource/asset_manager/asset_manager.h"


namespace Coconut {
    void RenderSystem::initialize(RenderSystemInitInfo init_info) {
        LOG_INFO("RenderSystem::initialize start");

        m_window_system = init_info.window_system;

        RHIInitInfo rhi_init_info;
        rhi_init_info.window_system = init_info.window_system;

        // 创建对象，并使用基类指针指向他们
        m_rhi               = std::make_shared<VulkanRHI>();
        m_render_pipeline   = std::make_shared<RenderPipeline>();
        m_render_resource   = std::make_shared<RenderResource>();
        m_camera_controller = std::make_shared<CameraController>();

        // 1. 初始化 RHI (instance / device / swapchain / depth / command buffer ...)
        m_rhi->initialize(rhi_init_info);

        // 2. 场景初始化
        //    策略:
        //      a) assert/scene.cscene 存在 -> 建立基础设施, 加载场景实体/组件,
        //         再按每个几何实体的"来源配方"重建 GPU 几何。
        //      b) 不存在 -> 空场景 (无模型, 只有相机/灯光)。
        auto render_resource = std::dynamic_pointer_cast<RenderResource>(m_render_resource);
        if (render_resource) {
            const char* k_default_scene = "assert/scene.cscene";
            bool has_saved_scene = std::filesystem::exists(k_default_scene) ||
                                   std::filesystem::exists(
                                       (std::filesystem::path("engine") / k_default_scene));

            if (has_saved_scene) {
                // 1. 建立 GPU 基础设施 (默认贴图/材质表/storage buffer)
                render_resource->initializeEmpty(m_rhi.get());

                // 2. 恢复所有实体/组件 (含几何来源配方 + 环境设置)
                std::string error;
                SceneEnvironmentSettings env;
                if (SceneSerializer::load(k_default_scene,
                                          render_resource->m_global_render_resource._render_scene,
                                          &error, &env)) {
                    LOG_INFO("Restored saved scene from '{}'", k_default_scene);
                } else {
                    LOG_WARN("Failed to restore saved scene ({}), keeping default entities", error);
                }

                // 3. 确保相机/灯光, 再按配方重建全部几何。
                //    贴图槽重新加载已合并进 rebuildGeometryFromRecipes() 末尾。
                render_resource->m_global_render_resource._render_scene.ensureSceneEntities();
                render_resource->rebuildGeometryFromRecipes(
                    g_runtime_global_context.m_resource_manager.get());

                // 3b. 恢复环境贴图 (场景里保存的, 若有效)
                if (env.enabled && !env.environment_map_path.empty()) {
                    render_resource->loadEnvironmentMap(env.environment_map_path);
                    render_resource->setEnvironmentIntensity(env.environment_intensity);
                    LOG_INFO("Restored environment map '{}' (intensity {})",
                             env.environment_map_path, env.environment_intensity);
                }
            } else {
                // 没有保存的场景 -> 空场景
                render_resource->initializeEmpty(m_rhi.get());
                LOG_INFO("No saved scene found, started with empty scene (no models)");
            }

            // 4. 默认环境贴图 (IBL)。
            //    只在场景没指定环境贴图时兜底加载默认值。
            if (!render_resource->hasEnvironmentMap()) {
                const char* k_default_env_map = "assert/grasslands_sunset_1k.exr";
                if (std::filesystem::exists(k_default_env_map) ||
                    std::filesystem::exists(std::filesystem::path("engine") / k_default_env_map)) {
                    render_resource->loadEnvironmentMap(k_default_env_map);
                } else {
                    LOG_INFO("Default environment map not found: {}", k_default_env_map);
                }
            }
        } else {
            LOG_ERROR("failed to cast RenderResourceBase to RenderResource");
        }

        // ---------------------------------------------------------------
        // 2b. 物理系统: 绑定当前场景 (RenderScene 由 RenderResource 持有,
        //     生命周期长于 PhysicsSystem)。实体对应的刚体在首次 update 时创建。
        // ---------------------------------------------------------------
        if (auto physics_resource = std::dynamic_pointer_cast<RenderResource>(m_render_resource)) {
            m_physics_system = std::make_shared<PhysicsSystem>();
            if (!m_physics_system->initialize(
                    &physics_resource->m_global_render_resource._render_scene)) {
                LOG_ERROR("Failed to initialize physics system");
                m_physics_system.reset();
            }
        }

        // ---------------------------------------------------------------
        // 2c. Lua 脚本系统: 同样绑定当前场景 (实体/组件直接读写同一份 ECS)
        // ---------------------------------------------------------------
        if (auto script_resource = std::dynamic_pointer_cast<RenderResource>(m_render_resource)) {
            m_lua_system = std::make_shared<LuaSystem>();
            if (!m_lua_system->initialize(
                    &script_resource->m_global_render_resource._render_scene)) {
                LOG_ERROR("Failed to initialize Lua script system");
                m_lua_system.reset();
            }
        }

        // 3. 初始化渲染管线 (render pass / pipeline / descriptor set)
        RenderPipelineInitInfo pipeline_init_info;
        pipeline_init_info.render_resource = m_render_resource;

        m_render_pipeline->m_rhi = m_rhi;
        m_render_pipeline->init(pipeline_init_info);

        m_initialized = true;

        LOG_INFO("RenderSystem::initialize end");
    }

    void RenderSystem::destroy() {
        if (!m_initialized) {
            return;
        }

        LOG_INFO("RenderSystem::destroy start");

        // 销毁顺序: 管线 (包含各 pass) -> 场景资源 -> RHI
        //
        // 1. 管线: 先关 ImGui backend 并销毁 render pass / pipeline / framebuffer
        if (m_render_pipeline) {
            m_render_pipeline->destroy();
            m_render_pipeline.reset();
        }

        // 1b. 脚本系统: 调用 on_destroy 并关闭 Lua 状态, 必须在场景资源销毁前
        if (m_lua_system) {
            m_lua_system->shutdown();
            m_lua_system.reset();
        }

        // 1c. 物理系统: 它只引用 RenderScene, 必须在场景资源销毁前关闭
        if (m_physics_system) {
            m_physics_system->shutdown();
            m_physics_system.reset();
        }

        // 2. 场景资源: 顶点/索引/贴图/材质 UBO/storage buffer
        //    必须在 RHI 之前, 且此时 device 仍然有效
        if (m_render_resource) {
            auto render_resource = std::dynamic_pointer_cast<RenderResource>(m_render_resource);
            if (render_resource) {
                render_resource->destroy();
            }
            m_render_resource.reset();
        }

        // 3. RHI: command pool / descriptor pool / VMA / swapchain / device / instance
        if (m_rhi) {
            m_rhi.reset();
        }

        m_window_system.reset();
        m_initialized = false;

        LOG_INFO("RenderSystem::destroy end");
    }

    void RenderSystem::tick() {
        if (!m_rhi || !m_render_pipeline) {
            return;
        }

        // ---------------------------------------------------------------
        // 0. 延迟资源销毁
        //
        //    上一帧 UI 追加图元时重建了顶点缓冲, 旧 buffer 进入待销毁队列。
        //    现在还没有任何命令录制, waitIdle 后安全释放。
        // ---------------------------------------------------------------
        if (m_render_resource) {
            auto resource = std::dynamic_pointer_cast<RenderResource>(m_render_resource);
            if (resource) {
                resource->flushPendingBufferDestroys();
                // 同步 ImGui 中修改的材质属性到 GPU (base color 等)
                resource->syncMaterials();
                // 处理上一帧 UI 请求的几何重建 (场景 Load 等)。
                // 必须在命令录制之前, 此时销毁旧资源安全。
                resource->processPendingRebuild(
                    g_runtime_global_context.m_resource_manager.get());
            }
        }

        // ---------------------------------------------------------------
        // 0a. ImGui NewFrame
        //
        //     必须在场景逻辑之前: InputSystem 依赖 ImGui 的 WantCaptureXXX
        //     来决定把输入路由给 UI 还是场景。
        // ---------------------------------------------------------------
        m_render_pipeline->beginFrame();

        // 0b. 输入路由: 读取当前帧的 WantCapture, 更新 Scene/UI 路由
        if (auto input_system = g_runtime_global_context.m_input_system) {
            input_system->update(m_window_system.get());
            input_system->dispatchToScene();
        }

        // 0b-2. 相机控制: 读输入 -> 修改相机 TransformComponent
        //       (ImGui 捕获输入时 InputSystem 会阻塞场景输入, 相机不会动)
        if (m_camera_controller && m_render_resource) {
            auto resource = std::dynamic_pointer_cast<RenderResource>(m_render_resource);
            float dt = g_runtime_global_context.m_time_system
                           ? g_runtime_global_context.m_time_system->rawDeltaTime()
                           : 0.0f;
            if (resource) {
                m_camera_controller->update(
                    g_runtime_global_context.m_input_system.get(),
                    resource->m_global_render_resource._render_scene,
                    dt);
            }
        }

        // ---------------------------------------------------------------
        // 0c. 资源系统: 推进异步加载
        //
        //    热重载不在这里做: 它需要重建 GPU 资源, 代价高且会打断渲染,
        //    由 UI 面板手动触发 (见 UIPass 的 Asset 面板)。
        // ---------------------------------------------------------------
        if (auto asset_manager = g_runtime_global_context.m_resource_manager) {
            asset_manager->pollAsyncLoads();
        }

        // ---------------------------------------------------------------
        // 0c-2. Lua 脚本: 在物理和渲染采集之前执行
        //       (脚本修改的 Transform 同一帧就能被物理/渲染看到;
        //        之后 UI 面板读到的也是本帧更新后的 running / last_error)
        // ---------------------------------------------------------------
        if (m_lua_system) {
            const float script_delta =
                g_runtime_global_context.m_time_system
                    ? g_runtime_global_context.m_time_system->rawDeltaTime()
                    : 0.0f;
            m_lua_system->update(script_delta);
        }

        // ---------------------------------------------------------------
        // 0d. 物理: 推进模拟并把动态刚体写回 Transform
        //     必须在 deferredRender 之前: 渲染采集绘制列表时需要最新变换。
        // ---------------------------------------------------------------
        if (m_physics_system) {
            const float physics_delta =
                g_runtime_global_context.m_time_system
                    ? g_runtime_global_context.m_time_system->rawDeltaTime()
                    : 0.0f;
            m_physics_system->update(physics_delta);
        }

        // ---------------------------------------------------------------
        // 0. 处理 swapchain 重建
        //
        //    触发条件 (任一):
        //      a) 窗口 framebuffer 尺寸变化 (WindowSystem 回调置位)
        //      b) 上一帧 acquire/present 报告 out-of-date
        //      c) RHI 的 swapchain generation 与已同步的代数不一致
        //
        //    c) 是兜底: 只要 RHI 侧重建过 swapchain (无论是谁触发的),
        //    这里一定能检测到并重建上层 image 相关资源, 不会漏。
        // ---------------------------------------------------------------
        const bool window_resized       = m_window_system && m_window_system->isResized();
        const bool swapchain_outdated   = m_rhi->isSwapchainOutOfDate();
        const bool generation_mismatch  = m_rhi->getSwapchainGeneration() != m_synced_swapchain_generation;

        if (window_resized || swapchain_outdated || generation_mismatch) {
            if (m_window_system) {
                m_window_system->clearResized();
            }

            if (!recreateSwapchain()) {
                // 最小化或重建失败: 跳过本帧, 但不要忙等把 CPU 打满
                // 必须结束 ImGui 帧, 否则下一帧 NewFrame 断言
                m_render_pipeline->endFrame();
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
                return;
            }
        }

        // prepare render command context:
        // 等待上一帧、获取 swapchain image、开始录制 command buffer
        if (!m_rhi->prepareContext()) {
            // swapchain 刚刚过期 (acquire 失败): 下一帧开头会触发重建
            m_render_pipeline->endFrame();
            return;
        }

        // render one frame (G-Buffer -> deferred lighting -> UI -> present)
        if (!m_render_pipeline->deferredRender(m_rhi, m_render_resource)) {
            // present 失败 (通常是 out-of-date), 下一帧重建
            m_render_pipeline->endFrame();
            return;
        }

        // 首帧已经 present, 这时再显示窗口:
        // 避免窗口先显示 Windows 默认白色背景, 等首帧渲染完才变黑
        if (!m_first_frame_presented && m_window_system) {
            // 确保首帧的 GPU 工作已完成, 显示窗口时已经有可用的 front buffer
            m_rhi->waitIdle();
            m_window_system->show();
            m_first_frame_presented = true;
        }
    }

    bool RenderSystem::recreateSwapchain() {
        if (!m_rhi) {
            return false;
        }

        // 1. RHI 重建 swapchain + image view + 深度图
        if (!m_rhi->recreateSwapchain()) {
            return false;
        }

        // 2. 各 pass 重建与 image 绑定的资源
        if (m_render_pipeline) {
            m_render_pipeline->recreateSwapchainResources();
        }

        // 3. 记录已同步的代数, 避免下一帧因 generation_mismatch 重复重建
        m_synced_swapchain_generation = m_rhi->getSwapchainGeneration();

        return true;
    }

    void RenderSystem::processSwapData() {
    }
}





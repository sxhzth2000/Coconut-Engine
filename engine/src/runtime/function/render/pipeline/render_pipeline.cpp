//
// Created by TanHao on 2026/1/12.
//

#include "render_pipeline.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include "runtime/function/render/rhi/vulkan/vulkan_rhi.h"
#include "runtime/function/render/pass/main_camera_pass.h"
#include "runtime/function/render/pass/direct_light_shadow_pass.h"
#include "runtime/function/render/pass/ui_pass.h"
#include "runtime/function/render/common/render_common.h"
#include "runtime/function/render/resource/render_resource.h"
#include "runtime/core/base/macro.h"
#include "runtime/core/input/input_system.h"
#include "runtime/core/time/time_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/window_system.h"


namespace Coconut {
    void RenderPipeline::init(RenderPipelineInitInfo init_info) {
        LOG_INFO("RenderPipeline::init start");

        // 创建 render pass 对象，用成员指针来管理
        m_main_camera_pass        = std::make_shared<MainCameraPass>();
        m_direct_light_shadow_pass = std::make_shared<DirectLightShadowPass>();
        m_ui_pass                 = std::make_shared<UIPass>();

        RenderPassCommonInfo pass_common_info;
        pass_common_info.rhi             = m_rhi;
        pass_common_info.render_resource = init_info.render_resource;

        m_main_camera_pass->setCommonInfo(pass_common_info);
        m_direct_light_shadow_pass->setCommonInfo(pass_common_info);
        m_ui_pass->setCommonInfo(pass_common_info);

        MainCameraPassInitInfo main_camera_init_info;
        main_camera_init_info.enble_fxaa = init_info.enable_fxaa;
        m_main_camera_pass->init(&main_camera_init_info);

        // shadow pass 依赖 storage buffer (由 MainCameraPass::initRingBuffer 创建)
        DirectLightShadowPassInitInfo shadow_init_info{};
        shadow_init_info.shadow_map_width  = 4096;
        shadow_init_info.shadow_map_height = 4096;
        m_direct_light_shadow_pass->init(&shadow_init_info);

        static_cast<MainCameraPass*>(m_main_camera_pass.get())
            ->setShadowResources(m_direct_light_shadow_pass->shadowImageView(),
                                 m_direct_light_shadow_pass->shadowSampler());
        static_cast<MainCameraPass*>(m_main_camera_pass.get())->setupFrameBufferDescriptorSet();

        // UI pass 在 main camera pass 之后执行, 负责把 swapchain image 转成 PresentSrc
        RenderPassInitInfo ui_init_info{};
        m_ui_pass->init(&ui_init_info);

        // 把 ECS 世界注入 UI pass, 供场景检视器使用
        if (init_info.render_resource) {
            auto resource = std::static_pointer_cast<RenderResource>(init_info.render_resource);
            if (resource) {
                static_cast<UIPass *>(m_ui_pass.get())
                    ->setRenderScene(&resource->m_global_render_resource._render_scene);
                // 追加图元需要访问 GPU 资源
                static_cast<UIPass *>(m_ui_pass.get())->setRenderResource(resource.get());
            }
        }

        LOG_INFO("RenderPipeline::init end");
    }

    void RenderPipeline::beginFrame() {
        if (m_ui_pass) {
            static_cast<UIPass*>(m_ui_pass.get())->beginFrame();
        }
    }

    void RenderPipeline::endFrame() {
        // 本帧要提前返回 (最小化 / acquire 失败 / 无相机):
        // NewFrame() 已经调用过, 必须调用 Render()/EndFrame() 收尾,
        // 否则下一帧 ImGui::NewFrame() 会断言 "Forgot to call Render()".
        ImGui::EndFrame();
    }

    void RenderPipeline::destroy() {
        LOG_INFO("RenderPipeline::destroy start");

        // 先销毁 UI pass: 它持有 ImGui backend, 依赖 device 与自己的 render pass
        if (m_ui_pass) {
            static_cast<UIPass *>(m_ui_pass.get())->destroy();
            m_ui_pass.reset();
        }

        if (m_main_camera_pass) {
            static_cast<MainCameraPass *>(m_main_camera_pass.get())->destroy();
            m_main_camera_pass.reset();
        }

        if (m_direct_light_shadow_pass) {
            m_direct_light_shadow_pass->destroy();
            m_direct_light_shadow_pass.reset();
        }

        m_rhi.reset();

        LOG_INFO("RenderPipeline::destroy end");
    }

    void RenderPipeline::recreateSwapchainResources() {
        LOG_INFO("RenderPipeline::recreateSwapchainResources start");

        // 主 pass 先重建: UIPass 的 render pass 需要正确的 swapchain 格式与尺寸。
        if (m_main_camera_pass) {
            static_cast<MainCameraPass *>(m_main_camera_pass.get())
                ->recreateSwapchainResources();
        }

        if (m_ui_pass) {
            static_cast<UIPass *>(m_ui_pass.get())->recreateSwapchainResources();
        }

        LOG_INFO("RenderPipeline::recreateSwapchainResources end");
    }

    bool RenderPipeline::preparePassData(std::shared_ptr<RenderResourceBase> render_resource) {
        auto resource = std::static_pointer_cast<RenderResource>(render_resource);

        if (!resource || !m_rhi) {
            return false;
        }

        // ---------------------------------------------------------------
        // 时间: 统一从 TimeSystem 取, 不再自己计时
        // ---------------------------------------------------------------
        TimeSystem *time_system = g_runtime_global_context.m_time_system
                                      ? g_runtime_global_context.m_time_system.get()
                                      : nullptr;

        if (time_system) {
            m_elapsed_time           = time_system->totalTime();
            m_ui_stats.fps           = time_system->fps();
            m_ui_stats.frame_time_ms = time_system->rawDeltaTime() * 1000.0f;
            m_ui_stats.total_time    = time_system->totalTime();
        }

        const vk::Extent2D extent = m_rhi->getSwapchainInfo().extent;
        const float aspect = extent.height != 0 ? static_cast<float>(extent.width) / extent.height : 1.0f;

        // ---------------------------------------------------------------
        // 场景级组件: 相机 / 灯光 (全部来自 ECS)
        //
        // UI 面板修改组件属性 -> 这里读取组件计算矩阵与光照参数。
        // ---------------------------------------------------------------
        auto& render_scene = resource->m_global_render_resource._render_scene;

        // 光照滑杆 -> 组件同步 (UI 仍保留这些便捷滑杆)
        render_scene.syncLightsFromSettings(m_ui_settings.light_intensity,
                                            m_ui_settings.ambient_intensity,
                                            m_ui_settings.sun_direction);

        // ---- 相机 ----
        // 相机完全由 TransformComponent 的标准 TRS 驱动:
        //   position -> 世界位置, rotation -> 朝向。
        // CameraComponent 只提供投影参数。没有第二套位置/旋转数据。
        const entt::entity camera_entity = render_scene.cameraEntity();
        CameraComponent* camera =
            (camera_entity != entt::null)
                ? render_scene.registry().try_get<CameraComponent>(camera_entity)
                : nullptr;

        glm::vec3 eye(0.0f);
        glm::mat4 view(1.0f);
        glm::mat4 projection(1.0f);

        if (camera) {
            TransformComponent* camera_transform =
                render_scene.registry().try_get<TransformComponent>(camera_entity);
            if (!camera_transform) {
                camera_transform =
                    &render_scene.registry().emplace<TransformComponent>(camera_entity);
            }

            // 世界矩阵 = TRS (相机没有父节点, local 即 world)
            const glm::mat4 camera_world = camera_transform->localMatrix();

            // 位置 = 矩阵平移列
            eye = glm::vec3(camera_world[3]);

            // view = inverse(world)。这是通用做法,
            // 相机的朝向/up/roll 全部包含在 rotation 里。
            view = glm::inverse(camera_world);

            // Vulkan: 深度范围 [0, 1]; 翻转 Y 轴匹配 Vulkan NDC
            projection = glm::perspectiveRH_ZO(glm::radians(camera->fov_degrees), aspect,
                                               camera->near_plane, camera->far_plane);
            projection[1][1] *= -1.0f;

            camera->computed_eye      = eye;
            camera->view_matrix       = view;
            camera->projection_matrix = projection;
        } else {
            // 场景中没有相机: 黑屏 (仍然走完整 render pass + submit 流程)
            LOG_WARN("No camera entity in scene, rendering black screen");
        }

        m_ui_stats.camera_position = eye;

        // ---------------------------------------------------------------
        // 每帧 uniform / storage buffer 数据
        // ---------------------------------------------------------------
        MeshPerframeStorageBufferObject perframe_object{};
        perframe_object.proj_view_matrix         = projection * view;
        perframe_object.inverse_proj_view_matrix = glm::inverse(perframe_object.proj_view_matrix);
        perframe_object.camera_position          = glm::vec4(eye, 1.0f);

        // ---- 方向光 (来自 LightComponent) ----
        const entt::entity dir_light_entity = render_scene.directionalLightEntity();
        LightComponent* dir_light =
            (dir_light_entity != entt::null)
                ? render_scene.registry().try_get<LightComponent>(dir_light_entity)
                : nullptr;

        if (dir_light && dir_light->enabled) {
            perframe_object.light_direction = glm::vec4(glm::normalize(dir_light->direction),
                                                        dir_light->intensity);
        } else {
            perframe_object.light_direction = glm::vec4(0.0f, -1.0f, 0.0f, 0.0f);
        }

        // ---- 点光源 (来自 LightComponent) ----
        const entt::entity point_light_entity = render_scene.pointLightEntity();
        LightComponent* point_light =
            (point_light_entity != entt::null)
                ? render_scene.registry().try_get<LightComponent>(point_light_entity)
                : nullptr;

        if (point_light && point_light->enabled) {
            perframe_object.point_light_position =
                glm::vec4(point_light->position, point_light->range);
            perframe_object.point_light_color =
                glm::vec4(point_light->color, point_light->intensity);
        }

        // ---- 环境光 (来自 AmbientLightComponent) ----
        glm::vec3 ambient_color(1.0f);
        float     ambient_intensity = 0.0f;
        const entt::entity ambient_entity = render_scene.ambientLightEntity();
        AmbientLightComponent* ambient =
            (ambient_entity != entt::null)
                ? render_scene.registry().try_get<AmbientLightComponent>(ambient_entity)
                : nullptr;

        if (ambient) {
            ambient_color     = ambient->color;
            ambient_intensity = ambient->intensity;
        }

        // 有环境贴图时, 环境光强度由 UI 的 Env intensity 控制 (IBL);
        // 无环境贴图时沿用 AmbientLightComponent 的强度 (常数环境项)。
        if (resource->m_global_render_resource._has_environment_map) {
            ambient_intensity = resource->m_global_render_resource._environment_intensity;
        }

        // rgb: 颜色, w: 环境光强度
        perframe_object.light_color = glm::vec4(ambient_color, ambient_intensity);

        const vk::Format swapchain_format = m_rhi->getSwapchainInfo().image_format;
        const bool is_srgb = swapchain_format == vk::Format::eB8G8R8A8Srgb ||
                             swapchain_format == vk::Format::eR8G8B8A8Srgb;

        // x: near, y: far, z: swapchain 是否 sRGB (shader 里决定是否需要手动 gamma 编码)
        // w: 透明材质的不透明度倍率, 由 ImGui 实时调节
        perframe_object.camera_near_far = glm::vec4(0.01f, 100.0f, is_srgb ? 1.0f : 0.0f,
                                                    m_ui_settings.glass_opacity);

        // ---- 方向光阴影矩阵 (简单正交投影, 以相机为中心) ----
        {
            glm::vec3 light_dir = glm::normalize(glm::vec3(perframe_object.light_direction));
            if (glm::length(light_dir) < 1e-4f) {
                light_dir = glm::vec3(0.0f, -1.0f, 0.0f);
            }

            const float ortho_size = 20.0f;
            // 收窄深度范围: 正交投影下 bias 是归一化深度, 深度跨度越大同样的 bias
            // 换算到世界空间越大 (0.1~100 时 0.003 约等于 0.3m 偏移 -> 接触阴影漏光)。
            const float near_plane = 5.0f;
            const float far_plane  = 55.0f;
            const glm::vec3 light_pos = eye - light_dir * 30.0f;
            glm::vec3 up = (std::abs(light_dir.y) > 0.99f) ? glm::vec3(0.0f, 0.0f, 1.0f)
                                                            : glm::vec3(0.0f, 1.0f, 0.0f);
            const glm::mat4 light_view = glm::lookAtRH(light_pos, eye, up);
            glm::mat4 light_proj = glm::orthoRH_ZO(-ortho_size, ortho_size, -ortho_size, ortho_size,
                                                   near_plane, far_plane);
            light_proj[1][1] *= -1.0f; // Vulkan NDC

            perframe_object.light_space_matrix = light_proj * light_view;
            const bool shadow_enabled = (dir_light && dir_light->enabled && dir_light->intensity > 0.0f);
            // bias: 归一化深度单位, 0.0005 * 50m ≈ 2.5cm (沿光方向), 足够压住 acne 又不会让接触阴影脱开
            perframe_object.shadow_params = glm::vec4(0.0005f, shadow_enabled ? 1.0f : 0.0f, 0.0f, 0.0f);

            if (m_direct_light_shadow_pass) {
                m_direct_light_shadow_pass->setLightSpaceMatrix(perframe_object.light_space_matrix);
            }
        }

        // -----------------------------------------------------------------
        // ECS 驱动绘制列表
        //
        // 每帧从 registry 收集: 不透明 -> G-Buffer, 透明 -> forward subpass。
        // 透明物体按与相机的距离从远到近排序 (正确的 alpha 混合顺序)。
        // -----------------------------------------------------------------
        auto& global_resource = resource->m_global_render_resource;

        global_resource._render_scene.updateWorldTransforms();

        // 每帧更新骨骼姿态:
        //   - 正在播放动画: 推进时间 -> 采样关节局部 TRS -> 重算蒙皮矩阵
        //   - 未播放: 直接按当前局部姿态 (Inspector 编辑 / 暂停帧) 重算
        {
            const float raw_dt =
                time_system ? time_system->rawDeltaTime() : (1.0f / 60.0f);
            const float skeleton_dt = glm::clamp(raw_dt, 0.0f, 0.1f);

            auto& registry = global_resource._render_scene.registry();
            auto  skel_view = registry.view<SkeletonComponent>();
            for (auto [skel_entity, skeleton] : skel_view.each()) {
                (void)skel_entity;
                const bool has_clip =
                    skeleton.current_animation >= 0 &&
                    skeleton.current_animation <
                        static_cast<int32_t>(skeleton.animations.size());
                if (has_clip && skeleton.playing) {
                    updateSkeletonAnimation(skeleton, skeleton_dt);
                } else {
                    updateSkeletonPose(skeleton);
                }
            }
        }

        global_resource._render_scene.collectDrawCalls(eye, global_resource._opaque_draw_calls,
                                                       global_resource._transparent_draw_calls);

        // 透明: 远的先画
        std::sort(global_resource._transparent_draw_calls.begin(),
                  global_resource._transparent_draw_calls.end(),
                  [](const RenderDrawCall& a, const RenderDrawCall& b) {
                      return a.view_depth > b.view_depth;
                  });

        // 合并成一次写入: storage buffer 的 slot i 对应第 i 个 draw call,
        // 顺序必须与 MainCameraPass 的绘制顺序完全一致。
        std::vector<glm::mat4> draw_matrices;
        std::vector<std::vector<glm::mat4>> draw_bones;
        draw_matrices.reserve(global_resource._opaque_draw_calls.size() +
                              global_resource._transparent_draw_calls.size());
        draw_bones.reserve(global_resource._opaque_draw_calls.size() +
                           global_resource._transparent_draw_calls.size());

        auto& draw_registry = global_resource._render_scene.registry();
        auto append_draw = [&](const RenderDrawCall& draw_call) {
            draw_matrices.push_back(draw_call.world_matrix);

            std::vector<glm::mat4> bones;
            if (draw_call.skin_index >= 0 && draw_call.entity != entt::null) {
                if (const auto* skeleton =
                        draw_registry.try_get<SkeletonComponent>(draw_call.entity)) {
                    bones.reserve(skeleton->joints.size());
                    for (const SkeletonPoseJoint& joint : skeleton->joints) {
                        bones.push_back(joint.skin_matrix);
                    }
                }
            }
            draw_bones.push_back(std::move(bones));
        };

        for (const RenderDrawCall& draw_call : global_resource._opaque_draw_calls) {
            append_draw(draw_call);
        }
        for (const RenderDrawCall& draw_call : global_resource._transparent_draw_calls) {
            append_draw(draw_call);
        }

        global_resource._draw_call_count = static_cast<uint32_t>(draw_matrices.size());
        global_resource._transparent_draw_call_count =
            static_cast<uint32_t>(global_resource._transparent_draw_calls.size());

        // -----------------------------------------------------------------
        // 材质数量变化时重建材质 descriptor set
        // (运行时追加图元会新增材质, 需要新的 descriptor)
        // -----------------------------------------------------------------
        const uint32_t material_count =
            static_cast<uint32_t>(global_resource._materials.size());

        if (material_count != m_last_material_count) {
            if (m_main_camera_pass) {
                static_cast<MainCameraPass*>(m_main_camera_pass.get())
                    ->refreshMaterialDescriptors();
            }
            m_last_material_count = material_count;
        }

        resource->updatePerFrameData(m_rhi->getCurrentFrameIndex(), perframe_object,
                                     draw_matrices, draw_bones);

        // ---------------------------------------------------------------
        // UI 统计数据
        // ---------------------------------------------------------------
        m_ui_stats.width          = extent.width;
        m_ui_stats.height         = extent.height;
        m_ui_stats.draw_calls     = resource->m_global_render_resource._draw_call_count;
        m_ui_stats.transparent_draw_calls =
            resource->m_global_render_resource._transparent_draw_call_count;
        m_ui_stats.vertex_count   = resource->m_global_render_resource._vertex_count;
        m_ui_stats.triangle_count = resource->m_global_render_resource._triangle_count;
        m_ui_stats.entity_count   = static_cast<uint32_t>(
            resource->m_global_render_resource._render_scene.entityCount());

        // ---------------------------------------------------------------
        // 应用 UI 设置的帧率上限
        // ---------------------------------------------------------------
        if (time_system) {
            time_system->setTargetFrameRate(m_ui_settings.target_frame_rate);
        }

            return true;
    }

    void RenderPipeline::forwardRender(std::shared_ptr<RHI> rhi, std::shared_ptr<RenderResourceBase> render_resource) {
        LOG_ERROR("forward rendering is not implemented, use deferredRender instead");
    }

    bool RenderPipeline::deferredRender(std::shared_ptr<RHI> rhi, std::shared_ptr<RenderResourceBase> render_resource) {
        if (!m_main_camera_pass || !rhi) {
            return false;
        }

        // 1. 更新每帧 / 每个 draw call 的数据
        //    返回 false 表示场景无效 (如没有相机) -> 不渲染 (黑屏)
        if (!preparePassData(render_resource)) {
            return false;
        }

        // 1b. 命令录制前更新运行时 descriptor (新材质 / 重载的环境贴图)。
        //     必须在 draw() 之前: command buffer 一旦录入就不能再更新这些 set。
        static_cast<MainCameraPass*>(m_main_camera_pass.get())->updateRuntimeDescriptors();

        // 2. 录制延迟渲染
        const uint32_t swapchain_image_index = rhi->getCurrentSwapchainImageIndex();
        const uint32_t frame_index           = rhi->getCurrentFrameIndex();

        // 2a. 方向光阴影贴图 (depth-only)
        if (m_direct_light_shadow_pass) {
            m_direct_light_shadow_pass->draw(frame_index);
        }

        // 2b. G-Buffer + deferred lighting + forward transparent
        static_cast<MainCameraPass *>(m_main_camera_pass.get())
            ->draw(swapchain_image_index, frame_index);

        // 3. 叠加 ImGui UI, 并把 swapchain image 转成 PresentSrc
        if (m_ui_pass) {
            static_cast<UIPass *>(m_ui_pass.get())
                ->draw(swapchain_image_index, m_ui_stats, m_ui_settings);
        }

        // 4. 提交并 present
        return rhi->submitRendering();
    }


}







//
// Created by TanHao on 2026/1/12.
//

#include "render_pipeline.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>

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
    namespace {
        // ---- 级联阴影 (CSM) 参数 ----
        // 最大阴影距离 (m): 超过这个视图空间深度的片元不再接收阴影
        constexpr float k_shadow_max_distance = 45.0f;
        // practical split 的线性/对数混合系数 (越大越偏向对数分割, 近处越精细)
        constexpr float k_shadow_split_lambda = 0.5f;
        // 世界空间深度 bias (m); 写入每级时按该级深度跨度换算为归一化深度
        constexpr float k_shadow_depth_bias_world = 0.02f;
        // 拟合每级正交盒时, 向光源方向额外多留的投射物深度范围 (m):
        // 切片之外但更靠近光源的物体 (树冠/角色上半身等) 也必须能投影到切片上
        constexpr float k_shadow_caster_near_margin = 20.0f;
        // 光空间视角距相机沿光线方向的放置距离 (m), 保证深度覆盖整个可视场景
        constexpr float k_shadow_light_anchor_distance = 60.0f;

        struct ShadowCascadeData {
            std::array<glm::mat4, k_shadow_cascade_count> matrices{};
            // 每级相机视锥切片 (接收阴影区域) 的 8 个角点, 光空间投影坐标 (clip/NDC, w=1)。
            // 顺序: 索引 0..3 为近平面环, 4..7 为远平面环; 每环按
            // (-x,-y) -> (+x,-y) -> (+x,+y) -> (-x,+y) 排列。
            // 阴影 pass 用它与沿光线扫掠的投射物包围盒做相交测试。
            std::array<std::array<glm::vec3, 8>, k_shadow_cascade_count> slice_corners{};
            glm::vec4 splits{1.0f, 2.0f, 4.0f, 8.0f};
            glm::vec4 bias{0.001f};
            glm::vec4 texel_world{0.01f};
        };

        // 按当前相机与方向光拟合 4 级级联的正交裁剪盒:
        //  - 分割距离: practical split scheme (对数/线性混合), 度量 = 视图空间深度
        //  - 每级: 取视锥切片 8 个角点的光空间包围盒, 正方形 + 纹素对齐 => 密度均匀且不爬行
        //  - 深度范围: 切片光空间深度向光源方向扩展 k_shadow_caster_near_margin
        void computeShadowCascades(const glm::vec3& eye, const glm::mat4& view,
                                   float fov_radians, float aspect, float camera_near,
                                   float camera_far, const glm::vec3& light_dir_in,
                                   uint32_t tile_resolution, ShadowCascadeData& out) {
            glm::vec3 light_dir = light_dir_in;
            if (glm::length(light_dir) < 1e-4f) {
                light_dir = glm::vec3(0.0f, -1.0f, 0.0f);
            }
            light_dir = glm::normalize(light_dir);

            const float max_distance = std::max(std::min(camera_far, k_shadow_max_distance),
                                                std::max(camera_near, 0.001f) + 0.01f);
            const float near_plane = std::max(camera_near, 0.001f);

            // 分割距离 (每级远平面, 视图空间深度)
            std::array<float, k_shadow_cascade_count> splits{};
            for (uint32_t i = 0; i < k_shadow_cascade_count; ++i) {
                const float p = static_cast<float>(i + 1) / static_cast<float>(k_shadow_cascade_count);
                const float log_split = near_plane * std::pow(max_distance / near_plane, p);
                const float uni_split = near_plane + (max_distance - near_plane) * p;
                splits[i] = k_shadow_split_lambda * log_split +
                            (1.0f - k_shadow_split_lambda) * uni_split;
            }
            splits[k_shadow_cascade_count - 1] = max_distance;

            // 相机基向量 (取自 view 矩阵的行)
            const glm::vec3 cam_right(view[0][0], view[1][0], view[2][0]);
            const glm::vec3 cam_up(view[0][1], view[1][1], view[2][1]);
            const glm::vec3 cam_forward(-view[0][2], -view[1][2], -view[2][2]);

            // 光空间视角: 放在相机后方足够远处沿光线方向看向相机,
            // 保证视锥切片 (以及切片外投射物) 的光空间深度都是正数
            const glm::vec3 light_origin = eye - light_dir * k_shadow_light_anchor_distance;
            const glm::vec3 up_hint =
                (std::abs(light_dir.y) > 0.99f) ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
            const glm::mat4 light_view = glm::lookAtRH(light_origin, light_origin + light_dir, up_hint);

            const float tan_half_fov = std::tan(fov_radians * 0.5f);

            float slice_near = near_plane;
            for (uint32_t c = 0; c < k_shadow_cascade_count; ++c) {
                const float slice_far = splits[c];

                float min_x = std::numeric_limits<float>::max();
                float max_x = std::numeric_limits<float>::lowest();
                float min_y = std::numeric_limits<float>::max();
                float max_y = std::numeric_limits<float>::lowest();
                float min_z = std::numeric_limits<float>::max();
                float max_z = std::numeric_limits<float>::lowest();

                // 切片角点: 近环在前, 远环在后, 环内顺序固定 (供阴影 culling 拓扑使用)
                static constexpr int k_ring[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
                std::array<glm::vec3, 8> slice_world_corners{};
                for (int layer = 0; layer < 2; ++layer) {
                    const float depth = (layer == 0) ? slice_near : slice_far;
                    const float half_h = tan_half_fov * depth;
                    const float half_w = half_h * aspect;
                    for (int k = 0; k < 4; ++k) {
                        const glm::vec3 world_corner =
                            eye + cam_forward * depth +
                            cam_right * (half_w * static_cast<float>(k_ring[k][0])) +
                            cam_up * (half_h * static_cast<float>(k_ring[k][1]));
                        slice_world_corners[layer * 4 + k] = world_corner;
                        const glm::vec3 lp =
                            glm::vec3(light_view * glm::vec4(world_corner, 1.0f));
                        min_x = std::min(min_x, lp.x);
                        max_x = std::max(max_x, lp.x);
                        min_y = std::min(min_y, lp.y);
                        max_y = std::max(max_y, lp.y);
                        min_z = std::min(min_z, lp.z);
                        max_z = std::max(max_z, lp.z);
                    }
                }

                // 正方形正交盒: 两个轴纹素密度一致
                const float extent = std::max(max_x - min_x, max_y - min_y);
                const float texel_world = std::max(extent, 1e-3f) / static_cast<float>(tile_resolution);

                // 中心对齐到纹素网格: 相机平移时阴影边缘不会爬行抖动
                const float center_x =
                    std::floor(((min_x + max_x) * 0.5f) / texel_world) * texel_world;
                const float center_y =
                    std::floor(((min_y + max_y) * 0.5f) / texel_world) * texel_world;

                const float half_extent = texel_world * static_cast<float>(tile_resolution) * 0.5f;
                const float left = center_x - half_extent;
                const float right = center_x + half_extent;
                const float bottom = center_y - half_extent;
                const float top = center_y + half_extent;

                // 光视图看向 -Z: 点的光空间深度 = -z; 向光源方向扩展 near 以容纳切片外投射物
                const float near_d = std::max(0.01f, -max_z - k_shadow_caster_near_margin);
                const float far_d = std::max(near_d + 0.05f, -min_z + 1.0f);

                // Vulkan NDC: y 轴向下, 需要把投影后的 y 取反。
                // 注意正交盒在光空间的 y 范围一般不对称 (bottom+top != 0),
                // ortho 矩阵的 y 平移项 -(top+bottom)/(top-bottom) 也必须一起变号:
                // 只做 light_proj[1][1] *= -1 会把 y_ndc 变成 -(a*y) + c,
                // 盒内点落到 [4.7, 6.7] 这类越界区间 (整个级联被裁掉/只露一条带),
                // 表现为转动视角时阴影沿盒边直线消失。
                // 直接交换 bottom/top 等价于对 NDC y 完整取反: y' = -(a*y + c)。
                glm::mat4 light_proj = glm::orthoRH_ZO(left, right, top, bottom, near_d, far_d);

                out.matrices[c] = light_proj * light_view;
                for (int k = 0; k < 8; ++k) {
                    out.slice_corners[c][k] = glm::vec3(
                        out.matrices[c] * glm::vec4(slice_world_corners[k], 1.0f));
                }
                out.splits[c] = slice_far;
                out.bias[c] = k_shadow_depth_bias_world / (far_d - near_d);
                out.texel_world[c] = texel_world;

                slice_near = slice_far;
            }
        }
    } // namespace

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
        shadow_init_info.shadow_map_width  = k_shadow_atlas_size;
        shadow_init_info.shadow_map_height = k_shadow_atlas_size;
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
        // 相机前向 = -view 矩阵第 3 行的旋转部分, 用于级联按视图空间深度选择
        perframe_object.camera_forward = glm::vec4(
            glm::vec3(-view[0][2], -view[1][2], -view[2][2]), 0.0f);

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

        // ---- 方向光级联阴影 (CSM): 4 级级联各自拟合正交裁剪盒 ----
        {
            const glm::vec3 light_dir =
                (glm::length(glm::vec3(perframe_object.light_direction)) > 1e-4f)
                    ? glm::normalize(glm::vec3(perframe_object.light_direction))
                    : glm::vec3(0.0f, -1.0f, 0.0f);

            ShadowCascadeData cascades{};
            if (camera) {
                computeShadowCascades(eye, view, glm::radians(camera->fov_degrees), aspect,
                                      camera->near_plane, camera->far_plane, light_dir,
                                      k_shadow_tile_size, cascades);
            }

            for (uint32_t c = 0; c < k_shadow_cascade_count; ++c) {
                perframe_object.light_space_matrices[c] = cascades.matrices[c];
            }
            const bool shadow_enabled = (dir_light && dir_light->enabled && dir_light->intensity > 0.0f);
            perframe_object.shadow_params = glm::vec4(k_shadow_depth_bias_world,
                                                      shadow_enabled ? 1.0f : 0.0f,
                                                      static_cast<float>(k_shadow_cascade_count), 0.0f);
            perframe_object.cascade_splits      = cascades.splits;
            perframe_object.cascade_bias        = cascades.bias;
            perframe_object.cascade_texel_world = cascades.texel_world;

            if (m_direct_light_shadow_pass) {
                m_direct_light_shadow_pass->setLightSpaceMatrices(cascades.matrices);
                m_direct_light_shadow_pass->setCascadeSliceCorners(cascades.slice_corners);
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

        // 为不透明 draw call 计算保守世界空间包围盒 (阴影 pass 按级联光空间盒裁剪投射物)
        resource->updateDrawCallWorldBounds(global_resource._opaque_draw_calls);

        // 相邻的同网格+同材质实例合并为一次 instanced draw (必须在包围盒计算之后:
        // 组头 world_bounds 要并集组内所有实例的包围盒, 阴影裁剪据此按整组判断)
        const uint32_t opaque_batch_count =
            groupOpaqueDrawCalls(global_resource._opaque_draw_calls);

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

        // 实际提交的 draw call 数 = 不透明实例组数 + 透明实例数 (UI 统计用);
        // 实例 slot 数仍是 draw_matrices.size() (含被组吸收的占位项)
        global_resource._draw_call_count =
            opaque_batch_count + static_cast<uint32_t>(global_resource._transparent_draw_calls.size());
        global_resource._transparent_draw_call_count =
            static_cast<uint32_t>(global_resource._transparent_draw_calls.size());

        // -----------------------------------------------------------------
        // 材质数量变化时重建材质 descriptor set
        // (运行时追加图元会新增材质, 需要新的 descriptor)
        // -----------------------------------------------------------------
        const uint32_t material_count =
            static_cast<uint32_t>(global_resource._materials.size());

        // 材质新增 (追加/COW 克隆) 或某个材质的 descriptor 被置空 (换贴图) 时重建
        bool need_material_refresh = (material_count != m_last_material_count);
        if (!need_material_refresh) {
            for (const auto& material : global_resource._materials) {
                if (!material._descriptor_set) {
                    need_material_refresh = true;
                    break;
                }
            }
        }
        if (need_material_refresh) {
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







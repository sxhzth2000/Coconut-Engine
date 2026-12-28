//
// RenderResource: 生命周期与几何重建编排 (reset / rebuild / destroy)
//

#include "render_resource.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

#include <glm/gtc/type_ptr.hpp>

#include <OpenEXR/ImfRgbaFile.h>
#include <OpenEXR/ImfArray.h>
#include <OpenEXR/ImfInputFile.h>
#include <OpenEXR/ImfHeader.h>
#include <Imath/half.h>

#include "runtime/core/base/asset_path.h"
#include "runtime/core/base/macro.h"
#include "runtime/function/render/common/render_mesh.h"
#include "runtime/function/render/rhi/rhi.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/resource/primitives/primitive_mesh.h"

namespace Coconut {


    void RenderResource::processPendingRebuild(ResourceManager* asset_manager) {
        if (!m_pending_rebuild_request) {
            return;
        }
        m_pending_rebuild_request = false;

        // 此时处于 tick 开头 (命令录制之前), 旧资源可安全销毁。
        // 先归还上一帧的延迟销毁队列, 确保 pool 有空间。
        flushPendingBufferDestroys();
        rebuildGeometryFromRecipes(asset_manager);
        // 重建又入队了一批旧资源, 再次归还 (本帧尚未录制命令, 安全)。
        flushPendingBufferDestroys();
    }


    void RenderResource::rebuildGeometryFromRecipes(ResourceManager* asset_manager) {
        if (!m_rhi) {
            LOG_ERROR("RenderResource::rebuildGeometryFromRecipes: rhi is null");
            return;
        }

        auto& scene = m_global_render_resource._render_scene;
        auto& registry = scene.registry();

        // 1. 收集所有带几何配方的实体, 按场景顺序排序
        std::vector<entt::entity> entities;
        for (auto [entity, recipe] : registry.view<StaticMeshComponent>().each()) {
            (void)recipe;
            entities.push_back(entity);
        }
        std::sort(entities.begin(), entities.end(), [&](entt::entity a, entt::entity b) {
            uint32_t oa = static_cast<uint32_t>(a);
            uint32_t ob = static_cast<uint32_t>(b);
            if (const auto* ca = registry.try_get<SceneOrderComponent>(a)) oa = ca->order;
            if (const auto* cb = registry.try_get<SceneOrderComponent>(b)) ob = cb->order;
            return oa < ob;
        });

        // 2. 只重置 GPU 几何, 不触碰 registry (实体句柄必须保持有效)
        //
        //    注意: 不能在命令录制后立即 flush (那会销毁正被当前帧命令引用的 buffer)。
        //    本函数只能在 tick 开头 (flushPendingBufferDestroys 之后、命令录制之前) 调用。
        resetGpuGeometry();

        // 3. 逐个配方重建, 写回新的 index_start / material_index 到 submesh 结构
        for (entt::entity entity : entities) {
            StaticMeshComponent& recipe = registry.get<StaticMeshComponent>(entity);

            if (recipe.source == GeometrySource::Primitive) {
                Geometry geom;
                geom.type         = static_cast<GeometryType>(recipe.primitive_type);
                geom.half_extents = recipe.primitive_half_extents;
                geom.radius       = recipe.primitive_radius;
                geom.half_height  = recipe.primitive_half_height;

                uint32_t index_start = 0, index_count = 0;
                int32_t  material_index = -1;
                if (!appendPrimitive(geom, recipe.base_color,
                                     index_start, index_count, material_index)) {
                    LOG_ERROR("rebuildGeometryFromRecipes: appendPrimitive failed");
                    continue;
                }

                // 图元只有一个 submesh。
                // 关键: 必须保留旧的材质编辑 (含用户设置的贴图路径), 否则
                // 保存场景 -> 加载场景 -> 重建几何后, 贴图路径会被这个空 submesh
                // 覆盖丢失, 导致纹理无法还原。与下方模型分支保留 old_subs[i].material
                // 的语义保持一致。
                const bool had_old_material = !recipe.submeshes.empty();

                SubMesh sub;
                sub.index_start = index_start;
                sub.index_count = index_count;
                sub.local_transform = glm::mat4(1.0f);

                if (had_old_material) {
                    sub.material = recipe.submeshes[0].material;
                } else {
                    sub.material.base_color_factor = recipe.base_color;
                    sub.material.metallic_factor  = 0.0f;
                    sub.material.roughness_factor = 0.55f;
                }
                sub.material.material_index = material_index;
                recipe.submeshes.assign(1, sub);

            } else {
                if (!asset_manager || recipe.source_path.empty()) {
                    LOG_WARN("rebuildGeometryFromRecipes: no source for model entity");
                    continue;
                }
                std::string error;
                auto scene_data = asset_manager->loadSync(recipe.source_path, &error);
                if (!scene_data) {
                    LOG_ERROR("rebuildGeometryFromRecipes: load failed '{}': {}",
                              recipe.source_path, error);
                    continue;
                }

                // 同资源只 append 一次: 之后同 source_path 的实体共享同一段几何索引
                // 与同一个材质索引 (材质在编辑时由 syncMaterials / detachMaterialIfShared 做 COW)。
                // 这样同网格同材质的多个实例 (index_start/index_count/material_index 相同)
                // 才会被 groupOpaqueDrawCalls 合并成一次 instanced draw。
                std::vector<AppendedSubMesh> submeshes;
                auto template_it = m_shared_model_templates.find(recipe.source_path);
                if (template_it != m_shared_model_templates.end()) {
                    submeshes = template_it->second;
                } else {
                    if (!appendScene(*scene_data, submeshes)) {
                        LOG_ERROR("rebuildGeometryFromRecipes: appendScene failed '{}'",
                                  recipe.source_path);
                        continue;
                    }
                    m_shared_model_templates.emplace(recipe.source_path, submeshes);
                }

                // 重建 submesh 结构 (保留已编辑的材质/贴图路径, 只更新索引)
                const size_t new_count = submeshes.size();
                std::vector<SubMesh> old_subs = std::move(recipe.submeshes);
                recipe.submeshes.clear();
                recipe.submeshes.resize(new_count);

                for (size_t i = 0; i < new_count; ++i) {
                    SubMesh& sub = recipe.submeshes[i];
                    sub.index_start = submeshes[i].index_start;
                    sub.index_count = submeshes[i].index_count;
                    // 节点世界变换每次都从素材刷新 (旧存档里是单位矩阵)。
                    sub.local_transform = submeshes[i].local_transform;
                    sub.skin_index      = submeshes[i].skin_index;

                    // 保留旧 submesh 的材质编辑 (若数量匹配), 否则用 glTF 默认
                    if (i < old_subs.size()) {
                        sub.material = old_subs[i].material;
                    } else {
                        sub.material.base_color_factor = submeshes[i].base_color;
                    }
                    sub.material.material_index = submeshes[i].material_index;

                    // 透明属性以素材为准, 永远从刚导入的材质刷新:
                    // 旧 .cscene 里存的是被覆盖过的 alpha_mode=0 (BUG 时期的存档),
                    // 保留旧值等于把 bug 一起加载回来。
                    sub.material.alpha_mode        = submeshes[i].alpha_mode;
                    sub.material.double_sided      = submeshes[i].double_sided;
                    sub.material.has_alpha_texture = submeshes[i].has_alpha_texture;
                }

                // 蒙皮网格: 若实体还没有骨骼组件 (旧 .cscene 或首次导入),
                // 从素材的 skin 构建绑定姿态。已有 SkeletonComponent (存档恢复)
                // 则保留用户编辑过的局部姿态。
                int32_t skin_index = -1;
                for (const AppendedSubMesh& s : submeshes) {
                    if (s.skin_index >= 0) {
                        skin_index = s.skin_index;
                        break;
                    }
                }
                if (skin_index >= 0 && !registry.all_of<SkeletonComponent>(entity)) {
                    SkeletonComponent skeleton;
                    if (buildSkeletonFromScene(*scene_data, skin_index, skeleton)) {
                        registry.emplace<SkeletonComponent>(entity, std::move(skeleton));
                        LOG_INFO("rebuildGeometryFromRecipes: built skeleton '{}' ({} joints, {} animations) for entity",
                                 registry.get<SkeletonComponent>(entity).name,
                                 registry.get<SkeletonComponent>(entity).joints.size(),
                                 registry.get<SkeletonComponent>(entity).animations.size());
                    } else {
                        LOG_WARN("rebuildGeometryFromRecipes: failed to build skeleton (skin {}) from '{}'",
                                 skin_index, recipe.source_path);
                    }
                } else if (skin_index >= 0) {
                    // 存档恢复的 SkeletonComponent 不包含动画轨道 (避免重复存储大段关键帧),
                    // 这里从素材补挂动画并恢复存档中的播放状态。
                    SkeletonComponent& skeleton = registry.get<SkeletonComponent>(entity);
                    if (skeleton.animations.empty()) {
                        buildSkeletonAnimationsFromScene(*scene_data, skin_index, skeleton);
                        const bool has_clip =
                            skeleton.current_animation >= 0 &&
                            skeleton.current_animation <
                                static_cast<int32_t>(skeleton.animations.size());
                        if (has_clip) {
                            applySkeletonAnimationAt(skeleton, skeleton.current_time);
                        } else {
                            updateSkeletonPose(skeleton);
                        }
                        LOG_INFO("rebuildGeometryFromRecipes: attached {} animations to skeleton '{}' for entity",
                                 skeleton.animations.size(), skeleton.name);
                    }
                }
            }

            // 透明标记只作为 UI 过滤 / 存档提示: 只要有一个 submesh 是 BLEND,
            // 实体就带 TransparentTag。真正的 G-Buffer/前向分流看 submesh 的
            // alpha_mode (见 RenderScene::collectDrawCalls)。
            const bool any_transparent =
                std::any_of(recipe.submeshes.begin(), recipe.submeshes.end(),
                            [](const SubMesh& s) { return s.material.alpha_mode == 2; });
            const bool has_tag = registry.all_of<TransparentTag>(entity);
            if (any_transparent && !has_tag) {
                registry.emplace<TransparentTag>(entity);
            } else if (!any_transparent && has_tag) {
                registry.remove<TransparentTag>(entity);
            }
        }

        LOG_INFO("rebuildGeometryFromRecipes: rebuilt {} entities", entities.size());

        // 几何重建完成后, 材质表已就绪。此时才能按 submesh 内嵌材质的贴图路径
        // 重新加载贴图 (否则会作用在旧的/空的材质表上, 被上面的重建覆盖)。
        applyTextureSlotsFromComponents();
    }


    void RenderResource::initializeEmpty() {
        initializeEmpty(m_rhi);
    }


    void RenderResource::resetGpuGeometry() {
        if (!m_rhi) {
            LOG_ERROR("RenderResource::resetGpuGeometry: rhi is null");
            return;
        }

        auto& global = m_global_render_resource;

        // ---------------------------------------------------------------
        // 1. 释放旧材质资源 (descriptor set + uniform buffer)
        //
        //    旧材质的 descriptor set 可能仍被在飞的 command buffer 引用,
        //    不能立即 free (否则 VUID-vkFreeDescriptorSets-00309)。
        //    descriptor set 入队延迟销毁; uniform buffer 由 VMA 管理,
        //    与 buffer 一样入队延迟销毁 (下一帧 waitIdle 后释放)。
        // ---------------------------------------------------------------
        for (MaterialRenderResource& material : global._materials) {
            if (material._descriptor_set) {
                m_pending_descriptor_set_frees.push_back(material._descriptor_set);
                material._descriptor_set = nullptr;
            }
            if (material._uniform_buffer) {
                m_pending_buffer_destroys.push_back(
                    VmaBuffer{material._uniform_buffer, material._uniform_buffer_allocation});
                material._uniform_buffer = nullptr;
                material._uniform_buffer_allocation = nullptr;
            }
        }
        global._materials.clear();

        // ---------------------------------------------------------------
        // 2. 释放旧贴图 (image + view), 同样入队延迟销毁
        // ---------------------------------------------------------------
        for (Texture& texture : global._textures) {
            if (texture._image_ || texture._image_view) {
                m_pending_texture_destroys.push_back(texture);
            }
        }
        global._textures.clear();

        // 默认贴图也入队延迟销毁
        m_pending_texture_destroys.push_back(global._default_white);
        m_pending_texture_destroys.push_back(global._default_black);
        m_pending_texture_destroys.push_back(global._default_flat_normal);
        m_pending_texture_destroys.push_back(global._default_metallic_roughness);
        global._default_white = Texture{};
        global._default_black = Texture{};
        global._default_flat_normal = Texture{};
        global._default_metallic_roughness = Texture{};

        // ---------------------------------------------------------------
        // 3. 清空 CPU 镜像 (不触碰 registry)
        // ---------------------------------------------------------------
        global._scene = SceneData{};
        m_cpu_positions.clear();
        m_cpu_normal_tangents.clear();
        m_cpu_uvs.clear();
        m_cpu_skins.clear();
        m_cpu_indices.clear();
        m_local_bounds_cache.clear();
        m_shared_model_templates.clear();
        rebuildMeshBuffers();  // 旧 mesh buffer 进入延迟销毁队列

        // ---------------------------------------------------------------
        // 4. 重建 GPU 基础设施: 默认贴图 + 空材质表
        //
        //    注意: 不重建 storage buffer! 它的 descriptor 在 MainCameraPass
        //    init 时绑定了特定 buffer; 这里重建会让 shader 继续读旧 buffer,
        //    导致 position 等数据传不到 GPU。storage buffer 每帧全量重写,
        //    无需重建, 且与几何无关。
        // ---------------------------------------------------------------
        createTextures();
        createMaterials();
    }

    void RenderResource::initializeEmpty(RHI* rhi) {
        m_rhi = rhi;
        if (!m_rhi) {
            LOG_ERROR("RenderResource::initializeEmpty: rhi is null");
            return;
        }

        resetGpuGeometry();

        // 空场景: 只有相机/灯光, 没有任何模型实体
        m_global_render_resource._render_scene.clear();
        m_global_render_resource._render_scene.ensureSceneEntities();

        LOG_INFO("RenderResource: initialized empty scene (no models)");
    }


    void RenderResource::flushPendingBufferDestroys() {
        if (!m_rhi) {
            return;
        }

        const bool has_work = !m_pending_buffer_destroys.empty() ||
                              !m_pending_descriptor_set_frees.empty() ||
                              !m_pending_texture_destroys.empty();
        if (!has_work) {
            return;
        }

        // 等待所有在飞帧完成, 确保没有任何 command buffer 引用这些资源
        m_rhi->waitIdle();

        for (VmaBuffer& buffer : m_pending_buffer_destroys) {
            m_rhi->destroyBuffer(buffer._buffer_, buffer.vmaAllocation);
        }
        m_pending_buffer_destroys.clear();

        // 归还 descriptor set 到 pool (此时命令已全部执行完)
        if (!m_pending_descriptor_set_frees.empty()) {
            m_rhi->freeDescriptorSets(m_pending_descriptor_set_frees);
            m_pending_descriptor_set_frees.clear();
        }

        // 销毁贴图 (image + view)
        for (Texture& texture : m_pending_texture_destroys) {
            destroyTexture(texture);
        }
        m_pending_texture_destroys.clear();
    }


    void RenderResource::destroy() {
        if (!m_rhi) {
            return;
        }

        // 先释放延迟队列中的旧缓冲 (此时正在 shutdown, waitIdle 安全)
        flushPendingBufferDestroys();

        auto& global_resource = m_global_render_resource;

        // ---------------------------------------------------------------
        // 1. 材质 uniform buffer
        //    注意: descriptor set 属于 RHI 的 descriptor pool, 随 pool 一起销毁,
        //    这里只释放 VMA 管理的 buffer。
        // ---------------------------------------------------------------
        for (MaterialRenderResource& material : global_resource._materials) {
            m_rhi->destroyBuffer(material._uniform_buffer, material._uniform_buffer_allocation);
            material._descriptor_set = nullptr;
            material._sampler        = nullptr;
            material._base_color_view           = nullptr;
            material._metallic_roughness_view   = nullptr;
            material._normal_view               = nullptr;
            material._occlusion_view            = nullptr;
            material._emissive_view             = nullptr;
        }
        global_resource._materials.clear();

        // ---------------------------------------------------------------
        // 2. 场景贴图 + 默认贴图
        // ---------------------------------------------------------------
        for (Texture& texture : global_resource._textures) {
            destroyTexture(texture);
        }
        global_resource._textures.clear();

        destroyTexture(global_resource._default_white);
        destroyTexture(global_resource._default_black);
        destroyTexture(global_resource._default_flat_normal);
        destroyTexture(global_resource._default_metallic_roughness);

        // 环境贴图 (若已加载)
        destroyTexture(global_resource._environment_map);
        global_resource._has_environment_map = false;

        // ---------------------------------------------------------------
        // 3. 网格缓冲 (3 个顶点流 + 索引)
        // ---------------------------------------------------------------
        auto& mesh_buffer = global_resource._meshBuffer;
        m_rhi->destroyBuffer(mesh_buffer._vertex_position_buffer._buffer_,
                             mesh_buffer._vertex_position_buffer.vmaAllocation);
        m_rhi->destroyBuffer(mesh_buffer._vertex_normal_tangent_buffer._buffer_,
                             mesh_buffer._vertex_normal_tangent_buffer.vmaAllocation);
        m_rhi->destroyBuffer(mesh_buffer._vertex_uv_buffer._buffer_,
                             mesh_buffer._vertex_uv_buffer.vmaAllocation);
        m_rhi->destroyBuffer(mesh_buffer._vertex_skin_buffer._buffer_,
                             mesh_buffer._vertex_skin_buffer.vmaAllocation);
        m_rhi->destroyBuffer(mesh_buffer._index_buffer._buffer_,
                             mesh_buffer._index_buffer.vmaAllocation);

        // ---------------------------------------------------------------
        // 4. 全局 storage buffer
        //    持久映射的 buffer 先 unmap 再销毁, 显式对称更清晰
        // ---------------------------------------------------------------
        auto& storage_buffer = global_resource._storageBuffer;
        if (storage_buffer._vmaAllocation) {
            m_rhi->unmapBuffer(storage_buffer._vmaAllocation);
            storage_buffer._mappedData = nullptr;
        }
        m_rhi->destroyBuffer(storage_buffer._buffer, storage_buffer._vmaAllocation);

        // ---------------------------------------------------------------
        // 5. CPU 侧数据
        // ---------------------------------------------------------------
        global_resource._scene = SceneData{};
        global_resource._draw_model_matrices.clear();
        global_resource._draw_call_count             = 0;
        global_resource._transparent_draw_call_count = 0;
        global_resource._vertex_count                = 0;
        global_resource._triangle_count              = 0;

        m_rhi = nullptr;
    }



}  // namespace Coconut

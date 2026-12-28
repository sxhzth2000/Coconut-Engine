//
// RenderResource: CPU 镜像、网格缓冲与 draw call 数据 (geometry)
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

    bool RenderResource::computeLocalBounds(const StaticMeshComponent& mesh, glm::vec3& out_min,
                                            glm::vec3& out_max,
                                            const SkeletonComponent* skeleton) const {
        bool      any = false;
        glm::vec3 bounds_min(std::numeric_limits<float>::max());
        glm::vec3 bounds_max(std::numeric_limits<float>::lowest());

        for (const SubMesh& sub : mesh.submeshes) {
            if (sub.index_count == 0) {
                continue;
            }
            const size_t begin = sub.index_start;
            const size_t end   = begin + static_cast<size_t>(sub.index_count);
            if (end > m_cpu_indices.size()) {
                continue;
            }

            const bool use_skin = (sub.skin_index >= 0) && (skeleton != nullptr) &&
                                  !skeleton->joints.empty();

            for (size_t i = begin; i < end; ++i) {
                const uint32_t vertex_index = m_cpu_indices[i];
                if (vertex_index >= m_cpu_positions.size()) {
                    continue;
                }
                glm::vec4 local_pos = m_cpu_positions[vertex_index].position;

                if (use_skin && vertex_index < m_cpu_skins.size()) {
                    const MeshVertexSkin& skin = m_cpu_skins[vertex_index];
                    const float weight_sum =
                        skin.weights.x + skin.weights.y + skin.weights.z + skin.weights.w;
                    if (weight_sum > 1e-5f) {
                        glm::vec4 skinned(0.0f);
                        float     used_weight = 0.0f;
                        for (int c = 0; c < 4; ++c) {
                            const float weight = skin.weights[c];
                            if (weight <= 0.0f) {
                                continue;
                            }
                            const int32_t joint =
                                static_cast<int32_t>(std::lround(skin.joints[c]));
                            if (joint < 0 ||
                                joint >= static_cast<int32_t>(skeleton->joints.size())) {
                                continue;
                            }
                            skinned += weight *
                                       (skeleton->joints[static_cast<size_t>(joint)].skin_matrix *
                                        local_pos);
                            used_weight += weight;
                        }
                        if (used_weight > 1e-5f) {
                            local_pos = skinned / used_weight;
                        }
                    }
                }

                const glm::vec3 pos = glm::vec3(sub.local_transform * local_pos);
                bounds_min = glm::min(bounds_min, pos);
                bounds_max = glm::max(bounds_max, pos);
                any        = true;
            }
        }

        if (!any) {
            return false;
        }
        out_min = bounds_min;
        out_max = bounds_max;
        return true;
    }


    namespace {
        inline glm::vec3 boundsCorner(const glm::vec3& mn, const glm::vec3& mx, int index) {
            return glm::vec3((index & 1) ? mx.x : mn.x,
                             (index & 2) ? mx.y : mn.y,
                             (index & 4) ? mx.z : mn.z);
        }
    }  // namespace


    void RenderResource::updateDrawCallWorldBounds(std::vector<RenderDrawCall>& draw_calls) {
        const auto& registry = m_global_render_resource._render_scene.registry();

        for (RenderDrawCall& draw_call : draw_calls) {
            draw_call.world_bounds.valid = false;
            if (draw_call.index_count == 0) {
                continue;
            }

            // 局部 (绑定空间) AABB: 同一段索引几何只算一次
            const uint64_t cache_key =
                (static_cast<uint64_t>(draw_call.index_start) << 32) |
                static_cast<uint64_t>(draw_call.index_count);
            auto it = m_local_bounds_cache.find(cache_key);
            if (it == m_local_bounds_cache.end()) {
                CachedLocalBounds local{};
                local.overall.min = glm::vec3(std::numeric_limits<float>::max());
                local.overall.max = glm::vec3(std::numeric_limits<float>::lowest());

                auto expand_bounds = [](CachedBounds& b, const glm::vec3& p) {
                    b.min = glm::min(b.min, p);
                    b.max = glm::max(b.max, p);
                    b.valid = true;
                };

                const size_t begin = draw_call.index_start;
                const size_t end = std::min<size_t>(
                    begin + static_cast<size_t>(draw_call.index_count), m_cpu_indices.size());
                for (size_t i = begin; i < end; ++i) {
                    const uint32_t vertex_index = m_cpu_indices[i];
                    if (vertex_index >= m_cpu_positions.size()) {
                        continue;
                    }
                    const glm::vec3 p(m_cpu_positions[vertex_index].position);
                    expand_bounds(local.overall, p);

                    if (vertex_index >= m_cpu_skins.size()) {
                        continue;
                    }
                    const MeshVertexSkin& skin = m_cpu_skins[vertex_index];
                    for (int c = 0; c < 4; ++c) {
                        if (skin.weights[c] <= 1e-6f) {
                            continue;
                        }
                        const int32_t joint = static_cast<int32_t>(std::lround(skin.joints[c]));
                        if (joint < 0 || joint >= static_cast<int32_t>(k_max_bones_per_draw)) {
                            continue;
                        }
                        if (local.joints.size() <= static_cast<size_t>(joint)) {
                            local.joints.resize(static_cast<size_t>(joint) + 1);
                        }
                        if (!local.joints[static_cast<size_t>(joint)].valid) {
                            local.joints[static_cast<size_t>(joint)].min =
                                glm::vec3(std::numeric_limits<float>::max());
                            local.joints[static_cast<size_t>(joint)].max =
                                glm::vec3(std::numeric_limits<float>::lowest());
                        }
                        expand_bounds(local.joints[static_cast<size_t>(joint)], p);
                    }
                }
                it = m_local_bounds_cache.emplace(cache_key, std::move(local)).first;
            }

            const CachedLocalBounds& local = it->second;
            if (!local.overall.valid) {
                continue;
            }

            glm::vec3 world_min(std::numeric_limits<float>::max());
            glm::vec3 world_max(std::numeric_limits<float>::lowest());
            auto expand_corners = [&](const CachedBounds& b, const glm::mat4& matrix) {
                if (!b.valid) {
                    return;
                }
                for (int corner = 0; corner < 8; ++corner) {
                    const glm::vec3 p =
                        glm::vec3(matrix * glm::vec4(boundsCorner(b.min, b.max, corner), 1.0f));
                    world_min = glm::min(world_min, p);
                    world_max = glm::max(world_max, p);
                }
            };

            const SkeletonComponent* skeleton = nullptr;
            if (draw_call.skin_index >= 0 && draw_call.entity != entt::null) {
                skeleton = registry.try_get<SkeletonComponent>(draw_call.entity);
            }

            // 绑定姿态整体盒兜底 (未蒙皮 / 零权重顶点 / 关节越界)
            expand_corners(local.overall, draw_call.world_matrix);

            if (skeleton && !skeleton->joints.empty() && !local.joints.empty()) {
                // 蒙皮顶点 = Σ w_j * (skin_j * p), 是各骨骼变换结果的凸组合:
                // 每根骨骼只取"受它影响的顶点"的局部 AABB 变换到世界后取并集,
                // 比把整只模型 AABB 套到每根骨骼上紧得多。
                const size_t joint_count = std::min(
                    {local.joints.size(), skeleton->joints.size(),
                     static_cast<size_t>(k_max_bones_per_draw)});
                for (size_t j = 0; j < joint_count; ++j) {
                    expand_corners(local.joints[j],
                                   draw_call.world_matrix * skeleton->joints[j].skin_matrix);
                }
            }

            draw_call.world_bounds.min = world_min;
            draw_call.world_bounds.max = world_max;
            draw_call.world_bounds.valid = true;
        }
    }


    void RenderResource::rebuildMeshBuffers() {
        if (!m_rhi) {
            return;
        }

        auto& mesh_buffer = m_global_render_resource._meshBuffer;

        // 旧缓冲不能立即销毁: 当前帧可能已用它们录制命令, 且 3 帧在飞时
        // 更早的帧仍可能引用。推入延迟队列, 下一帧 waitIdle 后统一释放。
        m_pending_buffer_destroys.push_back(mesh_buffer._vertex_position_buffer);
        m_pending_buffer_destroys.push_back(mesh_buffer._vertex_normal_tangent_buffer);
        m_pending_buffer_destroys.push_back(mesh_buffer._vertex_uv_buffer);
        m_pending_buffer_destroys.push_back(mesh_buffer._vertex_skin_buffer);
        m_pending_buffer_destroys.push_back(mesh_buffer._index_buffer);

        // 清零当前句柄, 防止重复入队 / 被继续引用
        mesh_buffer._vertex_position_buffer       = VmaBuffer{};
        mesh_buffer._vertex_normal_tangent_buffer = VmaBuffer{};
        mesh_buffer._vertex_uv_buffer             = VmaBuffer{};
        mesh_buffer._vertex_skin_buffer           = VmaBuffer{};
        mesh_buffer._index_buffer                 = VmaBuffer{};

        if (m_cpu_positions.empty() || m_cpu_indices.empty()) {
            return;
        }

        // 蒙皮流长度必须与顶点数一致 (每个顶点一个 skin 槽, 非蒙皮顶点全 0)
        if (m_cpu_skins.size() < m_cpu_positions.size()) {
            m_cpu_skins.resize(m_cpu_positions.size());
        }

        m_rhi->createBufferVMA(m_cpu_positions.size() * sizeof(MeshVertexPosition),
                               vk::BufferUsageFlagBits::eVertexBuffer,
                               VMA_MEMORY_USAGE_CPU_TO_GPU,
                               mesh_buffer._vertex_position_buffer._buffer_,
                               mesh_buffer._vertex_position_buffer.vmaAllocation);
        m_rhi->mapBufferMemory(mesh_buffer._vertex_position_buffer.vmaAllocation,
                               m_cpu_positions.data(),
                               m_cpu_positions.size() * sizeof(MeshVertexPosition));

        m_rhi->createBufferVMA(m_cpu_normal_tangents.size() * sizeof(MeshVertexNormalTangent),
                               vk::BufferUsageFlagBits::eVertexBuffer,
                               VMA_MEMORY_USAGE_CPU_TO_GPU,
                               mesh_buffer._vertex_normal_tangent_buffer._buffer_,
                               mesh_buffer._vertex_normal_tangent_buffer.vmaAllocation);
        m_rhi->mapBufferMemory(mesh_buffer._vertex_normal_tangent_buffer.vmaAllocation,
                               m_cpu_normal_tangents.data(),
                               m_cpu_normal_tangents.size() * sizeof(MeshVertexNormalTangent));

        m_rhi->createBufferVMA(m_cpu_uvs.size() * sizeof(MeshVertexUV),
                               vk::BufferUsageFlagBits::eVertexBuffer,
                               VMA_MEMORY_USAGE_CPU_TO_GPU,
                               mesh_buffer._vertex_uv_buffer._buffer_,
                               mesh_buffer._vertex_uv_buffer.vmaAllocation);
        m_rhi->mapBufferMemory(mesh_buffer._vertex_uv_buffer.vmaAllocation, m_cpu_uvs.data(),
                               m_cpu_uvs.size() * sizeof(MeshVertexUV));

        m_rhi->createBufferVMA(m_cpu_skins.size() * sizeof(MeshVertexSkin),
                               vk::BufferUsageFlagBits::eVertexBuffer,
                               VMA_MEMORY_USAGE_CPU_TO_GPU,
                               mesh_buffer._vertex_skin_buffer._buffer_,
                               mesh_buffer._vertex_skin_buffer.vmaAllocation);
        m_rhi->mapBufferMemory(mesh_buffer._vertex_skin_buffer.vmaAllocation, m_cpu_skins.data(),
                               m_cpu_skins.size() * sizeof(MeshVertexSkin));

        m_rhi->createBufferVMA(m_cpu_indices.size() * sizeof(uint32_t),
                               vk::BufferUsageFlagBits::eIndexBuffer,
                               VMA_MEMORY_USAGE_CPU_TO_GPU,
                               mesh_buffer._index_buffer._buffer_,
                               mesh_buffer._index_buffer.vmaAllocation);
        m_rhi->mapBufferMemory(mesh_buffer._index_buffer.vmaAllocation, m_cpu_indices.data(),
                               m_cpu_indices.size() * sizeof(uint32_t));

        m_global_render_resource._vertex_count = static_cast<uint32_t>(m_cpu_positions.size());
        m_global_render_resource._triangle_count =
            static_cast<uint32_t>(m_cpu_indices.size() / 3);
    }


    namespace {
        // 节点变换的合法性检查。
        // 损坏的 glTF 节点数据 (全 0 / NaN) 直接使用会让该 submesh 塌缩成一个点,
        // 这里退回单位矩阵。
        bool is_usable_node_transform(const glm::mat4& m) {
            for (int column = 0; column < 4; ++column) {
                for (int row = 0; row < 4; ++row) {
                    if (!std::isfinite(m[column][row])) {
                        return false;
                    }
                }
            }

            const float det = glm::determinant(glm::mat3(m));
            return std::isfinite(det) && std::abs(det) > 1e-8f;
        }
    }  // namespace


    bool RenderResource::appendScene(const SceneData& scene,
                                     std::vector<AppendedSubMesh>& out_submeshes) {
        if (!m_rhi || scene.meshes.empty()) {
            return false;
        }

        out_submeshes.clear();

        // 诊断: 输出导入场景的 submesh 分布
        {
            size_t total_sub = 0;
            for (const auto& m : scene.meshes) {
                total_sub += m.m_submeshes.size();
            }
            LOG_INFO("appendScene: meshes={}, total_submeshes_in_source={}",
                     scene.meshes.size(), total_sub);
        }

        // ---- 1. 上传新模型的贴图到 GPU ----
        // 贴图索引偏移: 已有贴图数量。模型内的 texture_index 是局部索引,
        // 加上这个偏移得到 _textures 中的全局索引。
        const int32_t texture_base = static_cast<int32_t>(
            m_global_render_resource._textures.size());

        for (const auto& tex_data : scene.textures) {
            if (tex_data) {
                m_global_render_resource._textures.push_back(createTexture(*tex_data));
            } else {
                m_global_render_resource._textures.push_back(Texture{});
            }
        }

        // 当前 CPU 镜像的大小, 作为顶点/索引偏移基准
        const uint32_t vertex_offset = static_cast<uint32_t>(m_cpu_positions.size());
        const uint32_t index_offset  = static_cast<uint32_t>(m_cpu_indices.size());

        uint32_t local_vertex_offset = vertex_offset;
        uint32_t local_index_offset  = index_offset;

        for (const StaticMeshData& mesh : scene.meshes) {
            if (!mesh.m_vertex_buffer_data || !mesh.m_index_buffer_data) {
                continue;
            }

            // 追加顶点 (转换为 GPU 布局)
            for (const MeshVertexData& vertex : *mesh.m_vertex_buffer_data) {
                MeshVertexPosition position{};
                position.position = glm::vec4(vertex.position, 1.0f);
                m_cpu_positions.push_back(position);

                MeshVertexNormalTangent nt{};
                nt.normal  = glm::vec4(vertex.normal, 0.0f);
                nt.tangent = glm::vec4(vertex.tangent, 0.0f);
                m_cpu_normal_tangents.push_back(nt);

                MeshVertexUV uv{};
                uv.texcoord = glm::vec4(vertex.uv, 0.0f, 0.0f);
                m_cpu_uvs.push_back(uv);

                MeshVertexSkin skin{};
                skin.joints  = vertex.joint_indices;
                skin.weights = vertex.weights;
                m_cpu_skins.push_back(skin);
            }

            // 追加索引 (加顶点偏移)
            for (uint32_t index : *mesh.m_index_buffer_data) {
                m_cpu_indices.push_back(local_vertex_offset + index);
            }
            local_vertex_offset += static_cast<uint32_t>(mesh.m_vertex_buffer_data->size());

            // 每个 submesh 创建一个材质 (取 glTF 材质参数)
            if (mesh.m_submeshes.empty()) {
                // 兜底: 解析结果没有 submesh 信息时, 用一个覆盖全部索引的
                // submesh 代替, 保证模型至少能被绘制 (材质用默认)。
                AppendedSubMesh appended{};
                appended.index_start = local_index_offset;
                appended.index_count = static_cast<uint32_t>(mesh.m_index_buffer_data->size());
                appended.local_transform =
                    is_usable_node_transform(mesh.m_local_transform) ? mesh.m_local_transform
                                                                    : glm::mat4(1.0f);
                appended.skin_index = mesh.skin_index;

                MaterialData fallback;
                fallback.metallic_factor  = 0.0f;
                fallback.roughness_factor = 0.55f;
                appended.material_index = appendMaterialFull(fallback, texture_base, appended);

                out_submeshes.push_back(appended);
                LOG_WARN("appendScene: mesh has no submeshes, using fallback covering {} indices",
                         appended.index_count);
            } else {
                for (const StaticMeshData::SubMesh& sub : mesh.m_submeshes) {
                    AppendedSubMesh appended{};
                    appended.index_start = local_index_offset + sub.index_start;
                    appended.index_count = sub.index_count;
                    // 节点世界变换: 顶点是节点局部坐标, 必须带出去。
                    appended.local_transform =
                        is_usable_node_transform(sub.model_matrix) ? sub.model_matrix
                                                                  : glm::mat4(1.0f);
                    appended.skin_index = mesh.skin_index;

                    int32_t material_index = -1;

                    if (sub.material_index >= 0 &&
                        sub.material_index < static_cast<int32_t>(scene.materials.size())) {
                        // 用完整材质 (含贴图) 创建
                        material_index = appendMaterialFull(scene.materials[sub.material_index],
                                                            texture_base, appended);
                    } else {
                        MaterialData fallback;
                        fallback.metallic_factor  = 0.0f;
                        fallback.roughness_factor = 0.55f;
                        material_index = appendMaterialFull(fallback, texture_base, appended);
                    }

                    appended.material_index = material_index;
                    out_submeshes.push_back(appended);
                }
            }

            local_index_offset += static_cast<uint32_t>(mesh.m_index_buffer_data->size());
        }

        // 重建 GPU 缓冲 (旧缓冲进入延迟销毁队列)
        rebuildMeshBuffers();

        LOG_INFO("appendScene: appended {} submeshes, total vertices={}, indices={}",
                 out_submeshes.size(), m_cpu_positions.size(), m_cpu_indices.size());

        return true;
    }


    bool RenderResource::appendPrimitive(const Geometry& geometry, const glm::vec4& base_color,
                                         uint32_t& out_index_start, uint32_t& out_index_count,
                                         int32_t& out_material_index) {
        if (!m_rhi) {
            return false;
        }

        // 1. 生成图元网格
        const PrimitiveMeshData mesh = PrimitiveMesh::generate(geometry);

        if (mesh.vertices.empty() || mesh.indices.empty()) {
            LOG_ERROR("appendPrimitive: generated empty mesh");
            return false;
        }

        // 2. 追加到 CPU 镜像 (顶点索引需要加上已有顶点数作为偏移)
        const uint32_t vertex_offset = static_cast<uint32_t>(m_cpu_positions.size());
        const uint32_t index_offset  = static_cast<uint32_t>(m_cpu_indices.size());

        for (const MeshVertexData& vertex : mesh.vertices) {
            MeshVertexPosition position{};
            position.position = glm::vec4(vertex.position, 1.0f);
            m_cpu_positions.push_back(position);

            MeshVertexNormalTangent normal_tangent{};
            normal_tangent.normal  = glm::vec4(vertex.normal, 0.0f);
            normal_tangent.tangent = glm::vec4(vertex.tangent, 0.0f);
            m_cpu_normal_tangents.push_back(normal_tangent);

            MeshVertexUV uv{};
            uv.texcoord = glm::vec4(vertex.uv, 0.0f, 0.0f);
            m_cpu_uvs.push_back(uv);

            // 图元非蒙皮: 权重全 0, 顶点着色器跳过蒙皮变换
            m_cpu_skins.push_back(MeshVertexSkin{});
        }

        for (uint32_t index : mesh.indices) {
            m_cpu_indices.push_back(vertex_offset + index);
        }

        // 3. 重建 GPU 缓冲
        rebuildMeshBuffers();

        // 4. 创建材质
        out_material_index = appendMaterial(base_color, 0.0f, 0.55f, 0);

        // 5. 重建该材质的 descriptor set (需要新的 descriptor)
        //    材质 descriptor set 由 MainCameraPass 统一分配,
        //    这里只保证 _uniform_buffer 与贴图 view 已就绪,
        //    descriptor set 会在下一帧由 RenderPipeline 检测到数量变化后重建。
        out_index_start = index_offset;
        out_index_count = static_cast<uint32_t>(mesh.indices.size());

        LOG_INFO("appendPrimitive: {} vertices={} indices={} index_range=[{}, {}) material={}",
                 PrimitiveMesh::nameOf(geometry.type), mesh.vertices.size(), mesh.indices.size(),
                 out_index_start, out_index_start + out_index_count, out_material_index);

        return true;
    }


    uint32_t RenderResource::indexCount() const {
        return static_cast<uint32_t>(m_cpu_indices.size());
    }


    void RenderResource::updatePerFrameData(uint32_t frame_index,
                                            const MeshPerframeStorageBufferObject& perframe_object,
                                            const std::vector<glm::mat4>&         model_matrices,
                                            const std::vector<std::vector<glm::mat4>>& bone_matrices) {
        auto& storage_buffer = m_global_render_resource._storageBuffer;

        if (!storage_buffer._mappedData) {
            return;
        }

        if (frame_index >= k_max_frames_in_flight) {
            frame_index = 0;
        }

        auto* base = static_cast<unsigned char*>(storage_buffer._mappedData);

        // 每帧写自己的区域, 3 帧在飞时互不覆盖
        const vk::DeviceSize perframe_offset = frame_index * k_per_frame_section_size;
        std::memcpy(base + perframe_offset, &perframe_object, sizeof(MeshPerframeStorageBufferObject));

        const size_t draw_count = std::min<size_t>(model_matrices.size(), k_max_draw_calls);
        const vk::DeviceSize per_draw_frame_offset =
            k_per_draw_offset + frame_index * k_per_draw_frame_stride;

        for (size_t i = 0; i < draw_count; ++i) {
            MeshPerdrawcallStorageBufferObject per_draw{};
            per_draw.model_matrix = model_matrices[i];

            // 骨骼矩阵: 每个 draw call 最多 k_max_bones_per_draw 个,
            // 未使用的槽保持单位矩阵 (与默认构造 { } 一致)
            if (i < bone_matrices.size()) {
                const std::vector<glm::mat4>& bones = bone_matrices[i];
                const size_t count = std::min<size_t>(bones.size(), k_max_bones_per_draw);
                for (size_t b = 0; b < count; ++b) {
                    per_draw.bone_matrices[b] = bones[b];
                }
            }

            std::memcpy(base + per_draw_frame_offset + i * k_per_draw_stride, &per_draw,
                        sizeof(MeshPerdrawcallStorageBufferObject));
        }

        m_rhi->flushBuffer(storage_buffer._vmaAllocation, 0, VK_WHOLE_SIZE);
    }

}  // namespace Coconut

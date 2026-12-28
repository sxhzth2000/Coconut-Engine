//
// gltf_loader_meshes.cpp: glTF 节点遍历、网格实例化与导入缩放归一化
//

#include "runtime/function/render/resource/gltf_loader_internal.h"
#include "runtime/function/render/resource/gltf_loader_utils.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "runtime/core/base/macro.h"

namespace Coconut {
    namespace gltf_loader {

        void loadGltfMeshes(const tinygltf::Model& model, SceneData& scene,
                            const std::string& resolved_path) {
        struct MeshInstanceDesc {
            int        mesh_index{-1};
            int        skin_index{-1};
            glm::mat4  world{1.0f};
        };

        auto appendMesh = [&](const tinygltf::Mesh& gltf_mesh, const glm::mat4& world_transform,
                              float import_scale, int skin_index) {
            StaticMeshData mesh_data;

            // 去掉导入时归一化掉的那部分单位换算缩放 (见下方 "导入缩放归一化")。
            // 矩阵除以均匀缩放等价于左乘 scale(1/s), 只影响长度, 不改变旋转。
            const glm::mat4 node_world = world_transform / import_scale;

            // 蒙皮网格: 按 glTF 规范忽略网格节点自身变换, 顶点保持网格局部坐标,
            // 由 SkeletonComponent 的 skin_matrix 完成绑定空间 -> 模型空间变换。
            const bool  is_skinned = (skin_index >= 0);
            const glm::mat4 render_transform = is_skinned ? glm::mat4(1.0f) : node_world;

            // 该 skin 的关节数 (用于裁剪非法关节下标)
            int joint_limit = static_cast<int>(k_max_skeleton_joints);
            if (is_skinned && skin_index < static_cast<int>(model.skins.size())) {
                joint_limit = std::min<int>(
                    joint_limit, static_cast<int>(model.skins[static_cast<size_t>(skin_index)].joints.size()));
            }

            auto vertices = std::make_shared<std::vector<MeshVertexData>>();
            auto indices  = std::make_shared<std::vector<uint32_t>>();

            for (const tinygltf::Primitive& primitive : gltf_mesh.primitives) {
                // 目前只支持三角形
                if (primitive.mode != -1 && primitive.mode != TINYGLTF_MODE_TRIANGLES) {
                    LOG_WARN("skip non-triangle primitive (mode={})", primitive.mode);
                    continue;
                }

                const auto position_it = primitive.attributes.find("POSITION");
                if (position_it == primitive.attributes.end()) {
                    LOG_WARN("primitive has no POSITION attribute");
                    continue;
                }

                const tinygltf::Accessor& position_accessor = model.accessors[position_it->second];
                const AccessorView position_view = getAccessorView(model, position_it->second, sizeof(float) * 3);

                if (!position_view.valid) {
                    LOG_ERROR("invalid POSITION accessor");
                    continue;
                }

                AccessorView normal_view;
                if (const auto it = primitive.attributes.find("NORMAL"); it != primitive.attributes.end()) {
                    normal_view = getAccessorView(model, it->second, sizeof(float) * 3);
                }

                AccessorView uv_view;
                if (const auto it = primitive.attributes.find("TEXCOORD_0"); it != primitive.attributes.end()) {
                    uv_view = getAccessorView(model, it->second, sizeof(float) * 2);
                }

                AccessorView tangent_view;
                if (const auto it = primitive.attributes.find("TANGENT"); it != primitive.attributes.end()) {
                    tangent_view = getAccessorView(model, it->second, sizeof(float) * 4);
                }

                // 蒙皮属性 JOINTS_0 / WEIGHTS_0
                const tinygltf::Accessor* joints_accessor  = nullptr;
                const tinygltf::Accessor* weights_accessor = nullptr;
                AccessorView              joints_view;
                AccessorView              weights_view;
                if (const auto it = primitive.attributes.find("JOINTS_0");
                    it != primitive.attributes.end() &&
                    it->second >= 0 &&
                    it->second < static_cast<int>(model.accessors.size())) {
                    joints_accessor = &model.accessors[it->second];
                    joints_view = getAccessorView(model, it->second,
                                                  4 * accessorComponentSize(joints_accessor->componentType));
                }
                if (const auto it = primitive.attributes.find("WEIGHTS_0");
                    it != primitive.attributes.end() &&
                    it->second >= 0 &&
                    it->second < static_cast<int>(model.accessors.size())) {
                    weights_accessor = &model.accessors[it->second];
                    weights_view = getAccessorView(model, it->second,
                                                   4 * accessorComponentSize(weights_accessor->componentType));
                }
                const bool has_skin_attributes =
                    joints_view.valid && weights_view.valid && joints_accessor && weights_accessor;

                std::vector<uint32_t> primitive_indices = readIndices(model, primitive.indices);

                const size_t vertex_count = position_accessor.count;

                // 非索引 primitive (glTF 允许省略 indices, 按顶点顺序绘制, 如 Fox/Fox.glb):
                // 生成 0..N-1 的连续索引, 后续统一走索引缓冲路径。
                if (primitive_indices.empty() && primitive.indices < 0) {
                    primitive_indices.resize(vertex_count);
                    for (size_t i = 0; i < vertex_count; ++i) {
                        primitive_indices[static_cast<size_t>(i)] = static_cast<uint32_t>(i);
                    }
                }

                const size_t base_vertex  = vertices->size();
                const size_t base_index   = indices->size();

                std::vector<MeshVertexData> primitive_vertices;
                primitive_vertices.resize(vertex_count);

                for (size_t i = 0; i < vertex_count; ++i) {
                    MeshVertexData vertex{};

                    vertex.position = readVec3(position_view, i);

                    vertex.normal = normal_view.valid ? readVec3(normal_view, i) : glm::vec3(0.0f);

                    if (uv_view.valid) {
                        // glTF 的纹理原点在左上角, 而我们把图像按行原样上传到 Vulkan,
                        // 采样坐标 (0,0) 也对应左上角, 因此这里不需要翻转 V。
                        vertex.uv = readVec2(uv_view, i);
                    } else {
                        vertex.uv = glm::vec2(0.0f);
                    }

                    if (tangent_view.valid) {
                        vertex.tangent = readVec3(tangent_view, i);
                    } else {
                        vertex.tangent = glm::vec3(0.0f);
                    }

                    // 蒙皮权重/关节下标 (无蒙皮属性或非蒙皮网格保持 0)
                    if (has_skin_attributes) {
                        glm::vec4 joint_indices =
                            readVec4Element(joints_view, *joints_accessor, i, false);
                        glm::vec4 weights = readVec4Element(
                            weights_view, *weights_accessor, i,
                            weights_accessor->componentType != TINYGLTF_COMPONENT_TYPE_FLOAT);

                        const float weight_sum =
                            weights.x + weights.y + weights.z + weights.w;
                        if (weight_sum > 1.0e-6f) {
                            weights /= weight_sum;

                            // 关节下标必须是 [0, joint_limit) 内的整数; 越界置 0 并丢弃该权重
                            for (int c = 0; c < 4; ++c) {
                                const int index =
                                    static_cast<int>(std::lround(joint_indices[c]));
                                if (index < 0 || index >= joint_limit) {
                                    joint_indices[c] = 0.0f;
                                    weights[c]       = 0.0f;
                                } else {
                                    joint_indices[c] = static_cast<float>(index);
                                }
                            }

                            const float valid_sum =
                                weights.x + weights.y + weights.z + weights.w;
                            if (valid_sum > 1.0e-6f) {
                                weights /= valid_sum;
                                vertex.joint_indices = joint_indices;
                                vertex.weights       = weights;
                            }
                        }
                    }

                    primitive_vertices[i] = vertex;
                }

                // 没有切线或者没有法线时补算
                bool need_tangents = !tangent_view.valid;
                for (const MeshVertexData& vertex : primitive_vertices) {
                    if (glm::length(vertex.normal) < 1e-6f) {
                        need_tangents = true;
                        break;
                    }
                }

                if (need_tangents) {
                    // 法线缺失时先由三角形计算面法线
                    for (size_t i = 0; i < primitive_vertices.size(); ++i) {
                        if (glm::length(primitive_vertices[i].normal) > 1e-6f) {
                            continue;
                        }

                        glm::vec3 accumulated_normal(0.0f);
                        for (size_t t = 0; t + 2 < primitive_indices.size(); t += 3) {
                            if (primitive_indices[t] != i && primitive_indices[t + 1] != i &&
                                primitive_indices[t + 2] != i) {
                                continue;
                            }

                            const glm::vec3& p0 = primitive_vertices[primitive_indices[t]].position;
                            const glm::vec3& p1 = primitive_vertices[primitive_indices[t + 1]].position;
                            const glm::vec3& p2 = primitive_vertices[primitive_indices[t + 2]].position;

                            accumulated_normal += glm::cross(p1 - p0, p2 - p0);
                        }

                        primitive_vertices[i].normal =
                            glm::length(accumulated_normal) > 1e-8f ? glm::normalize(accumulated_normal)
                                                                    : glm::vec3(0.0f, 0.0f, 1.0f);
                    }

                    computeTangents(primitive_vertices, primitive_indices);
                }

                // 合并到 mesh 级别
                vertices->insert(vertices->end(), primitive_vertices.begin(), primitive_vertices.end());

                for (uint32_t index : primitive_indices) {
                    indices->push_back(static_cast<uint32_t>(base_vertex) + index);
                }

                StaticMeshData::SubMesh submesh{};
                submesh.index_start   = static_cast<uint32_t>(base_index);
                submesh.index_count   = static_cast<uint32_t>(indices->size() - base_index);
                submesh.material_index =
                    (primitive.material >= 0 && primitive.material < static_cast<int>(scene.materials.size()))
                        ? primitive.material
                        : -1;
                submesh.model_matrix = render_transform;

                mesh_data.m_submeshes.push_back(submesh);
            }

            if (indices->empty()) {
                return;
            }

            mesh_data.m_vertex_buffer_data   = vertices;
            mesh_data.m_index_buffer_data    = indices;
            mesh_data.m_local_transform      = render_transform;
            mesh_data.skin_index             = skin_index;

            scene.meshes.push_back(std::move(mesh_data));
        };

        // ---------------------------------------------------------------------
        // 先收集所有 (mesh, 世界变换) 实例, 再统一决定导入缩放。
        // ---------------------------------------------------------------------
        std::vector<MeshInstanceDesc> mesh_instances;

        std::function<void(int, const glm::mat4&)> collectNode =
            [&](int node_index, const glm::mat4& parent_transform) {
                if (node_index < 0 || node_index >= static_cast<int>(model.nodes.size())) {
                    return;
                }

                const tinygltf::Node& node = model.nodes[node_index];

                const glm::mat4 world_transform = parent_transform * getNodeLocalTransform(node);

                if (node.mesh >= 0 && node.mesh < static_cast<int>(model.meshes.size())) {
                    mesh_instances.push_back({node.mesh, node.skin, world_transform});
                }

                for (int child : node.children) {
                    collectNode(child, world_transform);
                }
            };

        int scene_index = model.defaultScene;
        if (scene_index < 0 || scene_index >= static_cast<int>(model.scenes.size())) {
            scene_index = 0;
        }

        if (scene_index < static_cast<int>(model.scenes.size())) {
            for (int node_index : model.scenes[scene_index].nodes) {
                collectNode(node_index, glm::mat4(1.0f));
            }

            // 导入缩放归一化。
            // Sketchfab 等工具导出的 glTF 常把单位换算 (FBX 的 0.01) 留在节点上,
            // 而顶点其实已经烘焙成米制世界坐标; 照搬会让整车缩小 100 倍。
            // 这里取所有 mesh 世界缩放的"中位数", 只当归一化量级像单位换算
            // (0.01 / 100 这种) 时才除掉, 模型自身的设计缩放 (0.5x / 2x) 保持原样。
            float import_scale = 1.0f;
            if (!mesh_instances.empty()) {
                std::vector<float> scales;
                scales.reserve(mesh_instances.size());
                for (const auto& instance : mesh_instances) {
                    scales.push_back(getUniformScale(instance.world));
                }

                const size_t middle = scales.size() / 2;
                std::nth_element(scales.begin(), scales.begin() + middle, scales.end());
                const float median_scale = scales[middle];

                if (median_scale > 1e-3f && (median_scale < 0.1f || median_scale > 10.0f)) {
                    import_scale = median_scale;
                }
            }

            if (std::abs(import_scale - 1.0f) > 1e-4f) {
                LOG_WARN("loadScene {}: imported scale {:.4f} normalized to 1 "
                         "(mesh vertices are assumed to be authored in world units)",
                         resolved_path, import_scale);
            }

            scene.import_scale = import_scale;

            for (const MeshInstanceDesc& instance : mesh_instances) {
                appendMesh(model.meshes[instance.mesh_index], instance.world, import_scale,
                           instance.skin_index);
            }

            // 记录节点层级信息 (供后续 ECS/场景图使用)
            scene.root_nodes = model.scenes[scene_index].nodes;
            for (const tinygltf::Node& node : model.nodes) {
                SceneData::Node scene_node;
                scene_node.name            = node.name;
                scene_node.local_transform = getNodeLocalTransform(node);
                scene_node.children        = node.children;
                scene_node.mesh_index      = node.mesh;
                scene_node.skin_index      = node.skin;
                scene.nodes.push_back(std::move(scene_node));
            }
        }


        }

    }  // namespace gltf_loader
}  // namespace Coconut

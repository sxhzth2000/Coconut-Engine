//
// gltf_loader_utils.h: glTF 访问器读取与几何辅助 (glTF 加载内部使用)
//
// 所有函数 inline 放在头文件中, 供 materials / meshes / animation 三个
// 加载单元共享, 避免在每个 .cpp 重复实现。
//

#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <tiny_gltf.h>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/common/render_type.h"

namespace Coconut {
    namespace gltf_loader {


        // ---------------------------------------------------------------------
        // 访问器读取 (支持 bufferView.byteStride)
        // ---------------------------------------------------------------------
        struct AccessorView {
            const unsigned char* data   = nullptr;
            size_t               stride = 0;
            bool                 valid  = false;
        };

        inline AccessorView getAccessorView(const tinygltf::Model& model, int accessor_index, size_t element_size) {
            AccessorView view;

            if (accessor_index < 0 || accessor_index >= static_cast<int>(model.accessors.size())) {
                return view;
            }

            const tinygltf::Accessor& accessor = model.accessors[accessor_index];

            if (accessor.bufferView < 0 ||
                accessor.bufferView >= static_cast<int>(model.bufferViews.size())) {
                return view;
            }

            const tinygltf::BufferView& buffer_view = model.bufferViews[accessor.bufferView];

            if (buffer_view.buffer < 0 || buffer_view.buffer >= static_cast<int>(model.buffers.size())) {
                return view;
            }

            const tinygltf::Buffer& buffer = model.buffers[buffer_view.buffer];

            const size_t offset = buffer_view.byteOffset + accessor.byteOffset;
            if (offset >= buffer.data.size()) {
                return view;
            }

            view.data   = buffer.data.data() + offset;
            view.stride = buffer_view.byteStride != 0 ? buffer_view.byteStride : element_size;
            view.valid  = true;
            return view;
        }

        inline glm::vec3 readVec3(const AccessorView& view, size_t index) {
            const float* value = reinterpret_cast<const float*>(view.data + index * view.stride);
            return glm::vec3(value[0], value[1], value[2]);
        }

        inline glm::vec2 readVec2(const AccessorView& view, size_t index) {
            const float* value = reinterpret_cast<const float*>(view.data + index * view.stride);
            return glm::vec2(value[0], value[1]);
        }

        inline size_t accessorComponentSize(int component_type) {
            switch (component_type) {
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
                case TINYGLTF_COMPONENT_TYPE_BYTE:
                    return 1;
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
                case TINYGLTF_COMPONENT_TYPE_SHORT:
                    return 2;
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
                case TINYGLTF_COMPONENT_TYPE_INT:
                case TINYGLTF_COMPONENT_TYPE_FLOAT:
                    return 4;
                default:
                    return 4;
            }
        }

        // 读取 VEC4 访问器元素 (JOINTS_0 / WEIGHTS_0)。
        // normalize_integer: 整数分量按最大可表示值归一化 (WEIGHTS 需要, JOINTS 不需要)。
        inline glm::vec4 readVec4Element(const AccessorView& view, const tinygltf::Accessor& accessor,
                                  size_t index, bool normalize_integer) {
            glm::vec4 out(0.0f);
            if (!view.valid || index >= accessor.count) {
                return out;
            }

            const unsigned char* element = view.data + index * view.stride;

            for (int c = 0; c < 4; ++c) {
                switch (accessor.componentType) {
                    case TINYGLTF_COMPONENT_TYPE_FLOAT:
                        out[c] = reinterpret_cast<const float*>(element)[c];
                        break;
                    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: {
                        const float v = static_cast<float>(
                            reinterpret_cast<const uint8_t*>(element)[c]);
                        out[c] = normalize_integer ? v / 255.0f : v;
                        break;
                    }
                    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: {
                        const float v = static_cast<float>(
                            reinterpret_cast<const uint16_t*>(element)[c]);
                        out[c] = normalize_integer ? v / 65535.0f : v;
                        break;
                    }
                    default:
                        out[c] = 0.0f;
                        break;
                }
            }
            return out;
        }

        inline std::vector<uint32_t> readIndices(const tinygltf::Model& model, int accessor_index) {
            std::vector<uint32_t> indices;

            if (accessor_index < 0 || accessor_index >= static_cast<int>(model.accessors.size())) {
                return indices;
            }

            const tinygltf::Accessor& accessor = model.accessors[accessor_index];

            if (accessor.bufferView < 0 ||
                accessor.bufferView >= static_cast<int>(model.bufferViews.size())) {
                return indices;
            }

            const tinygltf::BufferView& buffer_view = model.bufferViews[accessor.bufferView];

            if (buffer_view.buffer < 0 || buffer_view.buffer >= static_cast<int>(model.buffers.size())) {
                return indices;
            }

            const tinygltf::Buffer& buffer = model.buffers[buffer_view.buffer];

            const unsigned char* base = buffer.data.data() + buffer_view.byteOffset + accessor.byteOffset;

            size_t element_size = 4;
            switch (accessor.componentType) {
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
                    element_size = 1;
                    break;
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
                    element_size = 2;
                    break;
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
                    element_size = 4;
                    break;
                default:
                    LOG_ERROR("unsupported index component type: {}", accessor.componentType);
                    return indices;
            }

            const size_t stride = buffer_view.byteStride != 0 ? buffer_view.byteStride : element_size;

            indices.resize(accessor.count);

            for (size_t i = 0; i < accessor.count; ++i) {
                const unsigned char* element = base + i * stride;
                switch (accessor.componentType) {
                    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
                        indices[i] = *reinterpret_cast<const uint8_t*>(element);
                        break;
                    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
                        indices[i] = *reinterpret_cast<const uint16_t*>(element);
                        break;
                    default:
                        indices[i] = *reinterpret_cast<const uint32_t*>(element);
                        break;
                }
            }

            return indices;
        }

        // ---------------------------------------------------------------------
        // 节点变换
        // ---------------------------------------------------------------------
        inline glm::mat4 getNodeLocalTransform(const tinygltf::Node& node) {
            if (node.matrix.size() == 16) {
                return glm::make_mat4(node.matrix.data());
            }

            glm::mat4 transform(1.0f);

            if (node.translation.size() == 3) {
                transform = glm::translate(transform, glm::vec3(node.translation[0], node.translation[1],
                                                                node.translation[2]));
            }

            if (node.rotation.size() == 4) {
                // glTF: (x, y, z, w), glm: (w, x, y, z)
                glm::quat rotation(static_cast<float>(node.rotation[3]), static_cast<float>(node.rotation[0]),
                                   static_cast<float>(node.rotation[1]), static_cast<float>(node.rotation[2]));
                transform *= glm::mat4_cast(rotation);
            }

            if (node.scale.size() == 3) {
                transform = glm::scale(transform, glm::vec3(node.scale[0], node.scale[1], node.scale[2]));
            }

            return transform;
        }

        // ---------------------------------------------------------------------
        // 矩阵的均匀缩放 (三个基向量长度的平均值)。
        // 用于识别 Sketchfab 等导出的 glTF 根节点上残留的单位换算缩放。
        // ---------------------------------------------------------------------
        inline float getUniformScale(const glm::mat4& m) {
            const float sx      = glm::length(glm::vec3(m[0]));
            const float sy      = glm::length(glm::vec3(m[1]));
            const float sz      = glm::length(glm::vec3(m[2]));
            const float average = (sx + sy + sz) / 3.0f;
            return (std::isfinite(average) && average > 1e-6f) ? average : 1.0f;
        }

        // ---------------------------------------------------------------------
        // 由 UV 计算切线 (glTF 资源经常不提供 TANGENT)
        // ---------------------------------------------------------------------
        inline void computeTangents(std::vector<MeshVertexData>& vertices, const std::vector<uint32_t>& indices) {
            if (vertices.empty()) {
                return;
            }

            std::vector<glm::vec3> tangents(vertices.size(), glm::vec3(0.0f));
            std::vector<glm::vec3> bitangents(vertices.size(), glm::vec3(0.0f));

            for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                const uint32_t i0 = indices[i + 0];
                const uint32_t i1 = indices[i + 1];
                const uint32_t i2 = indices[i + 2];

                if (i0 >= vertices.size() || i1 >= vertices.size() || i2 >= vertices.size()) {
                    continue;
                }

                const glm::vec3 edge1 = vertices[i1].position - vertices[i0].position;
                const glm::vec3 edge2 = vertices[i2].position - vertices[i0].position;

                const glm::vec2 delta_uv1 = vertices[i1].uv - vertices[i0].uv;
                const glm::vec2 delta_uv2 = vertices[i2].uv - vertices[i0].uv;

                const float determinant = delta_uv1.x * delta_uv2.y - delta_uv2.x * delta_uv1.y;
                if (glm::abs(determinant) < 1e-8f) {
                    continue;
                }

                const float reciprocal = 1.0f / determinant;

                const glm::vec3 tangent =
                    (edge1 * delta_uv2.y - edge2 * delta_uv1.y) * reciprocal;
                const glm::vec3 bitangent =
                    (edge2 * delta_uv1.x - edge1 * delta_uv2.x) * reciprocal;

                tangents[i0] += tangent;
                tangents[i1] += tangent;
                tangents[i2] += tangent;

                bitangents[i0] += bitangent;
                bitangents[i1] += bitangent;
                bitangents[i2] += bitangent;
            }

            for (size_t i = 0; i < vertices.size(); ++i) {
                const glm::vec3 normal = glm::normalize(vertices[i].normal);

                glm::vec3 tangent = tangents[i];
                if (glm::length(tangent) < 1e-8f) {
                    // 退化情况: 任意构造一个与法线垂直的切线
                    tangent = glm::cross(normal, glm::vec3(0.0f, 1.0f, 0.0f));
                    if (glm::length(tangent) < 1e-8f) {
                        tangent = glm::cross(normal, glm::vec3(1.0f, 0.0f, 0.0f));
                    }
                }

                // 正交化 (Gram-Schmidt)
                tangent = glm::normalize(tangent - normal * glm::dot(normal, tangent));

                // 保证与 bitangent 的左右手关系
                if (glm::dot(glm::cross(normal, tangent), bitangents[i]) < 0.0f) {
                    tangent = -tangent;
                }

                vertices[i].tangent = tangent;
            }
        }

    }  // namespace gltf_loader
}  // namespace Coconut

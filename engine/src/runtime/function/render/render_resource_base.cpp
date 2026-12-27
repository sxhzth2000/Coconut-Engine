//
// glTF 场景加载实现
//
#include "render_resource_base.h"

// -----------------------------------------------------------------------------
// stb / tinygltf 的实现只能出现一次。
// 注意: render_resource_base.h 已经通过 render_type.h 引入过 stb_image.h 的声明,
// 因此这里再定义 implementation 时, 只会编译一次实现 (stb 的实现段不受 include
// guard 保护, 重复包含会产生重复定义)。
// -----------------------------------------------------------------------------
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define TINYGLTF_IMPLEMENTATION
#define TINYGLTF_USE_STB_IMAGE
#define TINYGLTF_USE_STB_IMAGE_WRITE

#include <tiny_gltf.h>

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

#include "runtime/core/base/asset_path.h"
#include "runtime/core/base/macro.h"

namespace Coconut {

    namespace {

        // ---------------------------------------------------------------------
        // 访问器读取 (支持 bufferView.byteStride)
        // ---------------------------------------------------------------------
        struct AccessorView {
            const unsigned char* data   = nullptr;
            size_t               stride = 0;
            bool                 valid  = false;
        };

        AccessorView getAccessorView(const tinygltf::Model& model, int accessor_index, size_t element_size) {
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

        glm::vec3 readVec3(const AccessorView& view, size_t index) {
            const float* value = reinterpret_cast<const float*>(view.data + index * view.stride);
            return glm::vec3(value[0], value[1], value[2]);
        }

        glm::vec2 readVec2(const AccessorView& view, size_t index) {
            const float* value = reinterpret_cast<const float*>(view.data + index * view.stride);
            return glm::vec2(value[0], value[1]);
        }

        size_t accessorComponentSize(int component_type) {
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
        glm::vec4 readVec4Element(const AccessorView& view, const tinygltf::Accessor& accessor,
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

        std::vector<uint32_t> readIndices(const tinygltf::Model& model, int accessor_index) {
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
        glm::mat4 getNodeLocalTransform(const tinygltf::Node& node) {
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
        float getUniformScale(const glm::mat4& m) {
            const float sx      = glm::length(glm::vec3(m[0]));
            const float sy      = glm::length(glm::vec3(m[1]));
            const float sz      = glm::length(glm::vec3(m[2]));
            const float average = (sx + sy + sz) / 3.0f;
            return (std::isfinite(average) && average > 1e-6f) ? average : 1.0f;
        }

        // ---------------------------------------------------------------------
        // 由 UV 计算切线 (glTF 资源经常不提供 TANGENT)
        // ---------------------------------------------------------------------
        void computeTangents(std::vector<MeshVertexData>& vertices, const std::vector<uint32_t>& indices) {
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

    }  // namespace

    RenderResourceBase::~RenderResourceBase() = default;

    SceneData RenderResourceBase::loadScene(std::string filename) {
        const std::string resolved_path = resolveAssetPath(filename);

        LOG_INFO("Loading scene: {}", resolved_path);

        SceneData scene;

        tinygltf::Model    model;
        tinygltf::TinyGLTF loader;
        std::string        error;
        std::string        warning;

        // 让 tinygltf 保留图片的原始压缩数据 (jpg/png), 解码统一交给 stb。
        // 默认行为是 tinygltf 自己用 stb 把图片解码成 RGBA 像素并写回
        // image.image, 那样再调用 stbi_load_from_memory 会失败。
        loader.SetImagesAsIs(true);

        const std::string extension = resolved_path.substr(resolved_path.find_last_of('.') + 1);
        const bool        is_glb    = (extension == "glb" || extension == "GLB");

        bool loaded = is_glb ? loader.LoadBinaryFromFile(&model, &error, &warning, resolved_path)
                             : loader.LoadASCIIFromFile(&model, &error, &warning, resolved_path);

        if (!warning.empty()) {
            LOG_WARN("loadScene {} warning: {}", resolved_path, warning);
        }

        if (!error.empty()) {
            LOG_ERROR("loadScene {} error: {}", resolved_path, error);
        }

        if (!loaded) {
            LOG_ERROR("Failed to load glTF file: {}", resolved_path);
            return scene;
        }

        // ---------------------------------------------------------------------
        // 贴图: glTF texture index -> SceneData.textures index
        // ---------------------------------------------------------------------
        const std::filesystem::path gltf_directory =
            std::filesystem::path(resolved_path).parent_path();

        std::map<int, int>         image_to_texture_index;
        std::map<std::string, int> uri_to_texture_index;

        std::function<int(int, bool)> ensureTexture = [&](int texture_index, bool is_srgb) -> int {
            if (texture_index < 0 || texture_index >= static_cast<int>(model.textures.size())) {
                return -1;
            }

            const int image_index = model.textures[texture_index].source;
            if (image_index < 0 || image_index >= static_cast<int>(model.images.size())) {
                return -1;
            }

            const auto existing = image_to_texture_index.find(image_index);
            if (existing != image_to_texture_index.end()) {
                return existing->second;
            }

            const tinygltf::Image& image = model.images[image_index];

            // 同一个文件可能被 glTF 注册成多个 image, 按 uri 去重
            if (!image.uri.empty()) {
                const auto same_uri = uri_to_texture_index.find(image.uri);
                if (same_uri != uri_to_texture_index.end()) {
                    image_to_texture_index[image_index] = same_uri->second;
                    return same_uri->second;
                }
            }

            auto texture = std::make_shared<TextureData>();
            texture->m_is_srgb = is_srgb;
            texture->m_name    = image.name;

            int width = 0, height = 0, channels = 0;

            if (!image.image.empty()) {
                texture->m_pixels = stbi_load_from_memory(image.image.data(),
                                                          static_cast<int>(image.image.size()), &width, &height,
                                                          &channels, 4);
            } else if (!image.uri.empty()) {
                const std::filesystem::path texture_path = gltf_directory / image.uri;
                texture->m_pixels = stbi_load(texture_path.string().c_str(), &width, &height, &channels, 4);
            }

            if (!texture->m_pixels) {
                LOG_ERROR("failed to decode texture: {} ({})", image.uri, stbi_failure_reason());
                return -1;
            }

            texture->m_width     = width;
            texture->m_height    = height;
            texture->m_channels  = 4;
            texture->m_mip_levels = 1;
            // channels 是源文件的真实通道数 (由 stbi 返回, 与 req_comp 无关)
            // 4 通道说明源数据确实带 alpha, 3 通道说明 alpha 只是占位 255
            texture->m_has_alpha = channels >= 4;

            scene.textures.push_back(texture);

            const int scene_texture_index = static_cast<int>(scene.textures.size()) - 1;
            image_to_texture_index[image_index] = scene_texture_index;

            if (!image.uri.empty()) {
                uri_to_texture_index[image.uri] = scene_texture_index;
            }

            LOG_INFO("texture loaded: {} ({}x{}, srgb={})", image.uri, width, height, is_srgb);

            return scene_texture_index;
        };

        // ---------------------------------------------------------------------
        // 材质
        // ---------------------------------------------------------------------
        for (const tinygltf::Material& gltf_material : model.materials) {
            MaterialData material;

            material.name = gltf_material.name;

            const auto& pbr = gltf_material.pbrMetallicRoughness;

            if (pbr.baseColorFactor.size() == 4) {
                material.base_color_factor = glm::vec4(static_cast<float>(pbr.baseColorFactor[0]),
                                                       static_cast<float>(pbr.baseColorFactor[1]),
                                                       static_cast<float>(pbr.baseColorFactor[2]),
                                                       static_cast<float>(pbr.baseColorFactor[3]));
            }

            material.metallic_factor  = static_cast<float>(pbr.metallicFactor);
            material.roughness_factor = static_cast<float>(pbr.roughnessFactor);

            if (gltf_material.emissiveFactor.size() == 3) {
                material.emissive_factor = glm::vec3(static_cast<float>(gltf_material.emissiveFactor[0]),
                                                     static_cast<float>(gltf_material.emissiveFactor[1]),
                                                     static_cast<float>(gltf_material.emissiveFactor[2]));
            }

            material.double_sided      = gltf_material.doubleSided;
            material.alpha_mode_opaque = (gltf_material.alphaMode == "OPAQUE");
            material.alpha_cutoff      = static_cast<float>(gltf_material.alphaCutoff);

            if (gltf_material.alphaMode == "MASK") {
                material.alpha_mode = 1;
            } else if (gltf_material.alphaMode == "BLEND") {
                material.alpha_mode = 2;
            } else {
                material.alpha_mode = 0;
            }

            if (gltf_material.normalTexture.index >= 0) {
                material.normal_scale = static_cast<float>(gltf_material.normalTexture.scale);
            }

            if (gltf_material.occlusionTexture.index >= 0) {
                material.occlusion_strength =
                    static_cast<float>(gltf_material.occlusionTexture.strength);
            }

            material.base_color_texture_index =
                ensureTexture(pbr.baseColorTexture.index, true);
            material.metallic_roughness_texture_index =
                ensureTexture(pbr.metallicRoughnessTexture.index, false);
            material.normal_texture_index =
                ensureTexture(gltf_material.normalTexture.index, false);
            material.occlusion_texture_index =
                ensureTexture(gltf_material.occlusionTexture.index, false);
            material.emissive_texture_index =
                ensureTexture(gltf_material.emissiveTexture.index, true);

            // 记录 base color 贴图是否真的带 alpha 通道
            if (material.base_color_texture_index >= 0 &&
                material.base_color_texture_index < static_cast<int>(scene.textures.size())) {
                const auto& base_color_texture = scene.textures[material.base_color_texture_index];
                material.base_color_texture_has_alpha = base_color_texture && base_color_texture->m_has_alpha;

                if (!material.base_color_texture_has_alpha && material.alpha_mode == 2) {
                    LOG_WARN("material '{}' is BLEND but its base color texture '{}' has no alpha channel; "
                             "alpha will fall back to 1.0 and the surface will look opaque. "
                             "Re-export the texture as PNG/TGA with alpha, or bake transparency differently.",
                             material.name,
                             base_color_texture ? base_color_texture->m_name : std::string("?"));
                }
            }

            scene.materials.push_back(material);
        }

        // ---------------------------------------------------------------------
        // 节点 / 网格
        // ---------------------------------------------------------------------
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

        // ---------------------------------------------------------------------
        // 动画: glTF animation -> AnimationClip
        // ---------------------------------------------------------------------
        for (const tinygltf::Animation& gltf_animation : model.animations) {
            AnimationClip clip;
            clip.name = gltf_animation.name;

            for (const tinygltf::AnimationChannel& gltf_channel : gltf_animation.channels) {
                // 只处理节点属性轨道 (T/R/S), Morph 权重暂不支持
                if (gltf_channel.target_node < 0) {
                    continue;
                }

                if (gltf_channel.target_path != "translation" &&
                    gltf_channel.target_path != "rotation" &&
                    gltf_channel.target_path != "scale") {
                    continue;
                }

                if (gltf_channel.sampler < 0 ||
                    gltf_channel.sampler >= static_cast<int>(gltf_animation.samplers.size())) {
                    continue;
                }

                const tinygltf::AnimationSampler& sampler =
                    gltf_animation.samplers[gltf_channel.sampler];

                AnimationChannel channel;
                channel.target_node = gltf_channel.target_node;
                if (sampler.interpolation == "STEP") {
                    channel.interpolation = 1;
                } else if (sampler.interpolation == "CUBICSPLINE") {
                    channel.interpolation = 2;
                } else {
                    channel.interpolation = 0;
                }

                if (gltf_channel.target_path == "translation") {
                    channel.path            = AnimationChannel::Path::Translation;
                    channel.value_dimension = 3;
                } else if (gltf_channel.target_path == "rotation") {
                    channel.path            = AnimationChannel::Path::Rotation;
                    channel.value_dimension = 4;
                } else {
                    channel.path            = AnimationChannel::Path::Scale;
                    channel.value_dimension = 3;
                }

                // 时间轴
                if (sampler.input >= 0 &&
                    sampler.input < static_cast<int>(model.accessors.size())) {
                    const tinygltf::Accessor& time_accessor = model.accessors[sampler.input];
                    const AccessorView        time_view =
                        getAccessorView(model, sampler.input, sizeof(float));

                    if (time_view.valid) {
                        channel.times.resize(time_accessor.count);
                        for (size_t i = 0; i < time_accessor.count; ++i) {
                            const float* value =
                                reinterpret_cast<const float*>(time_view.data + i * time_view.stride);
                            channel.times[i] = value[0];

                            if (value[0] > clip.duration) {
                                clip.duration = value[0];
                            }
                        }
                    }
                }

                // 采样值
                if (sampler.output >= 0 &&
                    sampler.output < static_cast<int>(model.accessors.size())) {
                    const tinygltf::Accessor& value_accessor = model.accessors[sampler.output];
                    const size_t component_size = sizeof(float) * channel.value_dimension;
                    const AccessorView value_view =
                        getAccessorView(model, sampler.output, component_size);

                    if (value_view.valid) {
                        const size_t float_count =
                            value_accessor.count * channel.value_dimension;
                        channel.values.resize(float_count);

                        for (size_t i = 0; i < value_accessor.count; ++i) {
                            const float* value = reinterpret_cast<const float*>(
                                value_view.data + i * value_view.stride);
                            for (uint32_t c = 0; c < channel.value_dimension; ++c) {
                                channel.values[i * channel.value_dimension + c] = value[c];
                            }
                        }
                    }
                }

                if (!channel.times.empty() && !channel.values.empty()) {
                    clip.channels.push_back(std::move(channel));
                }
            }

            if (!clip.channels.empty()) {
                scene.animations.push_back(std::move(clip));
            }
        }

        // ---------------------------------------------------------------------
        // 骨骼: glTF skin -> SkeletonData
        // ---------------------------------------------------------------------
        for (const tinygltf::Skin& gltf_skin : model.skins) {
            SkeletonData skeleton;
            skeleton.name = gltf_skin.name;

            // 关节顺序必须与 glTF joints 数组一致
            // (顶点属性 joint_index 就是该数组的下标)
            skeleton.joints.resize(gltf_skin.joints.size());

            // 建立 node_index -> joint_index 的反查表, 用于计算 parent_joint
            std::map<int, int32_t> node_to_joint;
            for (size_t j = 0; j < gltf_skin.joints.size(); ++j) {
                node_to_joint[gltf_skin.joints[j]] = static_cast<int32_t>(j);
            }

            for (size_t j = 0; j < gltf_skin.joints.size(); ++j) {
                SkeletonJoint joint;
                joint.node_index = gltf_skin.joints[j];

                // 逆绑定矩阵来自 inverseBindMatrices accessor
                if (gltf_skin.inverseBindMatrices >= 0 &&
                    gltf_skin.inverseBindMatrices < static_cast<int>(model.accessors.size())) {
                    const tinygltf::Accessor& ib_accessor =
                        model.accessors[gltf_skin.inverseBindMatrices];
                    const AccessorView ib_view =
                        getAccessorView(model, gltf_skin.inverseBindMatrices, sizeof(float) * 16);

                    if (ib_view.valid && j < ib_accessor.count) {
                        const float* matrix =
                            reinterpret_cast<const float*>(ib_view.data + j * ib_view.stride);
                        // glTF 的矩阵是列主序, glm 也是列主序, 直接 memcpy
                        std::memcpy(&joint.inverse_bind_matrix[0][0], matrix,
                                    sizeof(float) * 16);
                    }
                }

                // 计算父关节: 在 glTF 节点树中找到该关节节点的父节点
                joint.parent_joint = -1;
                for (size_t parent_index = 0; parent_index < model.nodes.size(); ++parent_index) {
                    const tinygltf::Node& parent_node = model.nodes[parent_index];
                    for (int child : parent_node.children) {
                        if (child == joint.node_index) {
                            const auto it = node_to_joint.find(static_cast<int>(parent_index));
                            if (it != node_to_joint.end()) {
                                joint.parent_joint = it->second;
                            }
                            break;
                        }
                    }
                    if (joint.parent_joint >= 0) {
                        break;
                    }
                }

                skeleton.joints[j] = std::move(joint);
            }

            scene.skins.push_back(std::move(skeleton));
        }

        LOG_INFO("scene loaded: meshes={}, materials={}, textures={}, animations={}, skins={}",
                 scene.meshes.size(), scene.materials.size(), scene.textures.size(),
                 scene.animations.size(), scene.skins.size());

        return scene;
    }

    StaticMeshData RenderResourceBase::loadStaticMesh(std::string filename) {
        SceneData scene = loadScene(filename);

        StaticMeshData result;
        auto           vertices = std::make_shared<std::vector<MeshVertexData>>();
        auto           indices  = std::make_shared<std::vector<uint32_t>>();

        for (const StaticMeshData& mesh : scene.meshes) {
            if (!mesh.m_vertex_buffer_data || !mesh.m_index_buffer_data) {
                continue;
            }

            const uint32_t vertex_offset = static_cast<uint32_t>(vertices->size());
            const uint32_t index_offset  = static_cast<uint32_t>(indices->size());

            vertices->insert(vertices->end(), mesh.m_vertex_buffer_data->begin(),
                             mesh.m_vertex_buffer_data->end());

            for (uint32_t index : *mesh.m_index_buffer_data) {
                indices->push_back(vertex_offset + index);
            }

            for (const StaticMeshData::SubMesh& submesh : mesh.m_submeshes) {
                StaticMeshData::SubMesh merged = submesh;
                merged.index_start += index_offset;
                result.m_submeshes.push_back(merged);
            }
        }

        result.m_vertex_buffer_data = vertices;
        result.m_index_buffer_data  = indices;
        return result;
    }

    std::shared_ptr<TextureData> RenderResourceBase::loadTexture(std::string filename) {
        const std::string resolved_path = resolveAssetPath(filename);

        LOG_INFO("Loading texture: {}", resolved_path);

        auto texture = std::make_shared<TextureData>();

        int iw = 0, ih = 0, n = 0;
        texture->m_pixels = stbi_load(resolved_path.c_str(), &iw, &ih, &n, 4);

        if (!texture->m_pixels) {
            LOG_ERROR("Failed to load texture: {}", resolved_path);
            return nullptr;
        }

        texture->m_width      = iw;
        texture->m_height     = ih;
        texture->m_channels   = 4;
        texture->m_mip_levels = 1;
        // n 是源文件真实通道数 (req_comp 为 4 时 stbi 仍会返回原始通道数)
        texture->m_has_alpha  = n >= 4;

        LOG_INFO("Texture loaded: {}x{}, channels={}", iw, ih, n);
        return texture;
    }
}

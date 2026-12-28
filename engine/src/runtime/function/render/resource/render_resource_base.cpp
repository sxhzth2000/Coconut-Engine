//
// glTF 场景加载实现
//
#include "render_resource_base.h"
#include "runtime/function/render/resource/gltf_loader_internal.h"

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

        // 各阶段解析拆在 gltf_loader_*.cpp, 这里只做编排
        const std::filesystem::path gltf_directory =
            std::filesystem::path(resolved_path).parent_path();

        gltf_loader::loadGltfMaterials(model, scene, gltf_directory);
        gltf_loader::loadGltfMeshes(model, scene, resolved_path);
        gltf_loader::loadGltfAnimations(model, scene);
        gltf_loader::loadGltfSkins(model, scene);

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

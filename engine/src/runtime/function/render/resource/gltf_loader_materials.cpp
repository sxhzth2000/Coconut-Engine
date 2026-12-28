//
// gltf_loader_materials.cpp: glTF 贴图解码与材质参数解析
//

#include "runtime/function/render/resource/gltf_loader_internal.h"
#include "runtime/function/render/resource/gltf_loader_utils.h"

#include <filesystem>
#include <functional>
#include <map>

#include "runtime/core/base/macro.h"

namespace Coconut {
    namespace gltf_loader {

        void loadGltfMaterials(const tinygltf::Model& model, SceneData& scene,
                               const std::filesystem::path& gltf_directory) {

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


        }

    }  // namespace gltf_loader
}  // namespace Coconut

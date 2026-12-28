//
// RenderResource: 材质创建与 GPU uniform 同步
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

    void RenderResource::createMaterials() {
        auto& scene = m_global_render_resource._scene;
        auto& textures = m_global_render_resource._textures;

        m_global_render_resource._materials.clear();
        m_global_render_resource._materials.reserve(scene.materials.size());

        for (const MaterialData& material : scene.materials) {
            MaterialRenderResource material_resource{};

            material_resource._uniform_data.base_color_factor = material.base_color_factor;
            material_resource._uniform_data.emissive_factor =
                glm::vec4(material.emissive_factor, 1.0f);
            material_resource._uniform_data.metallic_factor   = material.metallic_factor;
            material_resource._uniform_data.roughness_factor  = material.roughness_factor;
            material_resource._uniform_data.normal_scale      = material.normal_scale;
            material_resource._uniform_data.occlusion_strength = material.occlusion_strength;
            material_resource._uniform_data.alpha_mode = static_cast<uint32_t>(material.alpha_mode);
            material_resource._uniform_data.is_double_sided = material.double_sided ? 1u : 0u;
            material_resource._uniform_data.alpha_cutoff    = material.alpha_cutoff;
            material_resource._uniform_data.has_alpha_texture =
                material.base_color_texture_has_alpha ? 1.0f : 0.0f;

            // 材质 uniform buffer
            m_rhi->createBufferVMA(sizeof(PBRMaterialUniformObject), vk::BufferUsageFlagBits::eUniformBuffer,
                                   VMA_MEMORY_USAGE_CPU_TO_GPU, material_resource._uniform_buffer,
                                   material_resource._uniform_buffer_allocation);
            m_rhi->mapBufferMemory(material_resource._uniform_buffer_allocation,
                                   &material_resource._uniform_data,
                                   sizeof(PBRMaterialUniformObject));

            auto resolve_view = [&](int texture_index, const Texture& fallback) -> vk::ImageView {
                if (texture_index >= 0 && texture_index < static_cast<int>(textures.size()) &&
                    textures[texture_index]._image_view) {
                    return textures[texture_index]._image_view;
                }
                return fallback._image_view;
            };

            auto& defaults = m_global_render_resource;

            material_resource._base_color_view = resolve_view(
                material.base_color_texture_index, defaults._default_white);
            material_resource._metallic_roughness_view = resolve_view(
                material.metallic_roughness_texture_index, defaults._default_metallic_roughness);
            material_resource._normal_view =
                resolve_view(material.normal_texture_index, defaults._default_flat_normal);
            material_resource._occlusion_view =
                resolve_view(material.occlusion_texture_index, defaults._default_white);
            material_resource._emissive_view =
                resolve_view(material.emissive_texture_index, defaults._default_black);

            material_resource._sampler = m_rhi->getOrCreateDefaultSampler(Default_Sampler_Linear);

            m_global_render_resource._materials.push_back(material_resource);

            LOG_INFO("material created: {} (blend={}, double_sided={})", material.name,
                     !material.alpha_mode_opaque, material.double_sided);
        }
    }


    void RenderResource::createGlobalStorageBuffer() {
        auto& storage_buffer = m_global_render_resource._storageBuffer;

        m_rhi->createBufferVMA(k_global_storage_buffer_size,
                               vk::BufferUsageFlagBits::eStorageBuffer | vk::BufferUsageFlagBits::eTransferDst,
                               VMA_MEMORY_USAGE_CPU_TO_GPU, storage_buffer._buffer,
                               storage_buffer._vmaAllocation);

        storage_buffer._mappedData = m_rhi->mapBuffer(storage_buffer._vmaAllocation);

        if (!storage_buffer._mappedData) {
            LOG_ERROR("failed to map global storage buffer");
        }
    }


    void RenderResource::syncMaterials() {
        if (!m_rhi) {
            return;
        }

        auto& scene = m_global_render_resource._render_scene;
        auto& materials = m_global_render_resource._materials;
        auto& registry = scene.registry();

        // 遍历所有 StaticMeshComponent 的 submesh, 把内嵌材质参数同步到 GPU uniform。
        auto view = registry.view<StaticMeshComponent>();
        for (auto [entity, static_mesh] : view.each()) {
            (void)entity;

            for (SubMesh& sub : static_mesh.submeshes) {
                PBRMaterialComponent& pbr = sub.material;
                const int32_t index = pbr.material_index;
                if (index < 0 || index >= static_cast<int32_t>(materials.size())) {
                    continue;
                }

                PBRMaterialUniformObject& uniform = materials[index]._uniform_data;

                PBRMaterialUniformObject expected{};
                expected.base_color_factor  = pbr.base_color_factor;
                expected.emissive_factor    = glm::vec4(pbr.emissive_factor, 1.0f);
                expected.metallic_factor    = pbr.metallic_factor;
                expected.roughness_factor   = pbr.roughness_factor;
                expected.normal_scale       = pbr.normal_scale;
                expected.occlusion_strength = pbr.occlusion_strength;
                expected.alpha_mode         = pbr.alpha_mode;
                expected.is_double_sided    = pbr.double_sided ? 1u : 0u;
                expected.alpha_cutoff       = pbr.alpha_cutoff;
                expected.has_alpha_texture  = pbr.has_alpha_texture ? 1.0f : 0.0f;

                // 平面图元 (地面/地板): 启用世界空间平铺, 0.5 次/米 = 一张贴图铺 2m。
                // 顶点 UV 在平面被放大后会被整体拉伸, 改用世界坐标投影后无论实体
                // 怎么缩放/旋转, 纹素密度都保持不变, 纹理自动重复。
                const bool is_plane_primitive =
                    static_mesh.source == GeometrySource::Primitive &&
                    static_cast<GeometryType>(static_mesh.primitive_type) == GeometryType::Plane;
                expected.world_uv_tiling =
                    is_plane_primitive ? glm::vec4(0.5f, 0.0f, 0.0f, 0.0f) : glm::vec4(0.0f);

                bool changed =
                    expected.base_color_factor  != uniform.base_color_factor ||
                    expected.emissive_factor    != uniform.emissive_factor ||
                    expected.metallic_factor    != uniform.metallic_factor ||
                    expected.roughness_factor   != uniform.roughness_factor ||
                    expected.normal_scale       != uniform.normal_scale ||
                    expected.occlusion_strength != uniform.occlusion_strength ||
                    expected.alpha_mode         != uniform.alpha_mode ||
                    expected.is_double_sided    != uniform.is_double_sided ||
                    expected.alpha_cutoff       != uniform.alpha_cutoff ||
                    expected.has_alpha_texture  != uniform.has_alpha_texture ||
                    expected.world_uv_tiling    != uniform.world_uv_tiling;

                if (changed) {
                    uniform = expected;
                    m_rhi->mapBufferMemory(materials[index]._uniform_buffer_allocation,
                                           &uniform, sizeof(PBRMaterialUniformObject));
                }
            }
        }
    }


    int32_t RenderResource::appendMaterial(const glm::vec4& base_color, float metallic,
                                           float roughness, uint32_t alpha_mode) {
        auto& materials = m_global_render_resource._materials;

        MaterialRenderResource material_resource{};

        material_resource._uniform_data.base_color_factor  = base_color;
        material_resource._uniform_data.emissive_factor    = glm::vec4(0.0f);
        material_resource._uniform_data.metallic_factor    = metallic;
        material_resource._uniform_data.roughness_factor   = roughness;
        material_resource._uniform_data.normal_scale       = 1.0f;
        material_resource._uniform_data.occlusion_strength = 1.0f;
        material_resource._uniform_data.alpha_mode         = alpha_mode;
        material_resource._uniform_data.is_double_sided    = 0;
        material_resource._uniform_data.alpha_cutoff       = 0.5f;
        // 无贴图, alpha 不可信 -> 0
        material_resource._uniform_data.has_alpha_texture  = 0.0f;

        m_rhi->createBufferVMA(sizeof(PBRMaterialUniformObject),
                               vk::BufferUsageFlagBits::eUniformBuffer,
                               VMA_MEMORY_USAGE_CPU_TO_GPU,
                               material_resource._uniform_buffer,
                               material_resource._uniform_buffer_allocation);
        m_rhi->mapBufferMemory(material_resource._uniform_buffer_allocation,
                               &material_resource._uniform_data,
                               sizeof(PBRMaterialUniformObject));

        // 无贴图: 用默认贴图填充 descriptor
        material_resource._sampler = m_rhi->getOrCreateDefaultSampler(Default_Sampler_Linear);

        auto& global_resource = m_global_render_resource;
        material_resource._base_color_view = global_resource._default_white._image_view;
        material_resource._metallic_roughness_view =
            global_resource._default_metallic_roughness._image_view;
        material_resource._normal_view     = global_resource._default_flat_normal._image_view;
        material_resource._occlusion_view  = global_resource._default_white._image_view;
        material_resource._emissive_view   = global_resource._default_black._image_view;

        materials.push_back(material_resource);
        const int32_t index = static_cast<int32_t>(materials.size()) - 1;

        LOG_INFO("appendMaterial: index={} color=({:.2f},{:.2f},{:.2f},{:.2f})", index,
                 base_color.x, base_color.y, base_color.z, base_color.w);

        return index;
    }


    int32_t RenderResource::appendMaterialFull(const MaterialData& material,
                                               int32_t texture_base,
                                               AppendedSubMesh& out_info) {
        auto& materials = m_global_render_resource._materials;
        auto& textures  = m_global_render_resource._textures;
        auto& defaults  = m_global_render_resource;

        MaterialRenderResource mr{};

        // ---- PBR 参数 ----
        mr._uniform_data.base_color_factor  = material.base_color_factor;
        mr._uniform_data.emissive_factor    = glm::vec4(material.emissive_factor, 1.0f);
        mr._uniform_data.metallic_factor    = material.metallic_factor;
        mr._uniform_data.roughness_factor   = material.roughness_factor;
        mr._uniform_data.normal_scale       = material.normal_scale;
        mr._uniform_data.occlusion_strength = material.occlusion_strength;
        mr._uniform_data.alpha_mode         = static_cast<uint32_t>(material.alpha_mode);
        mr._uniform_data.is_double_sided    = material.double_sided ? 1u : 0u;
        mr._uniform_data.alpha_cutoff       = material.alpha_cutoff;
        mr._uniform_data.has_alpha_texture  =
            material.base_color_texture_has_alpha ? 1.0f : 0.0f;

        // ---- 贴图 view (全局索引 = 局部索引 + texture_base) ----
        auto resolve_view = [&](int local_index, int32_t& out_global,
                                const Texture& fallback) -> vk::ImageView {
            out_global = -1;
            if (local_index >= 0) {
                const int32_t global = texture_base + local_index;
                if (global >= 0 && global < static_cast<int32_t>(textures.size()) &&
                    textures[global]._image_view) {
                    out_global = global;
                    return textures[global]._image_view;
                }
            }
            return fallback._image_view;
        };

        mr._base_color_view = resolve_view(material.base_color_texture_index,
                                           out_info.base_color_texture, defaults._default_white);
        mr._metallic_roughness_view = resolve_view(material.metallic_roughness_texture_index,
                                                   out_info.metallic_roughness_texture,
                                                   defaults._default_metallic_roughness);
        mr._normal_view = resolve_view(material.normal_texture_index,
                                       out_info.normal_texture, defaults._default_flat_normal);
        mr._occlusion_view = resolve_view(material.occlusion_texture_index,
                                          out_info.occlusion_texture, defaults._default_white);
        mr._emissive_view = resolve_view(material.emissive_texture_index,
                                         out_info.emissive_texture, defaults._default_black);

        // 若 base color 有真实贴图, Factor 应为白色 (glTF 规范)
        if (out_info.base_color_texture >= 0) {
            mr._uniform_data.base_color_factor = glm::vec4(1.0f);
        }

        mr._sampler = m_rhi->getOrCreateDefaultSampler(Default_Sampler_Linear);

        // ---- uniform buffer ----
        m_rhi->createBufferVMA(sizeof(PBRMaterialUniformObject),
                               vk::BufferUsageFlagBits::eUniformBuffer,
                               VMA_MEMORY_USAGE_CPU_TO_GPU,
                               mr._uniform_buffer, mr._uniform_buffer_allocation);
        m_rhi->mapBufferMemory(mr._uniform_buffer_allocation,
                               &mr._uniform_data, sizeof(PBRMaterialUniformObject));

        materials.push_back(mr);
        const int32_t index = static_cast<int32_t>(materials.size()) - 1;
        out_info.base_color = material.base_color_factor;

        // 把透明相关属性一起带出去: 调用方 (loadModel / 几何重建) 要写进
        // PBRMaterialComponent, 否则 syncMaterials() 会用组件默认的
        // alpha_mode=0 覆盖掉这里的 2, 玻璃就退化成不透明面片。
        out_info.alpha_mode   = static_cast<uint32_t>(material.alpha_mode);
        out_info.double_sided = material.double_sided;
        // "贴图带 alpha" 只在 base color 贴图真的绑定上时才成立:
        // 没有贴图时 MaterialData 里的默认值是 true, 会让 shader 误以为
        // 有可信 alpha (无贴图 + factor.a=1 的 BLEND 材质会变成全不透明)。
        out_info.has_alpha_texture =
            (out_info.base_color_texture >= 0) && material.base_color_texture_has_alpha;

        LOG_INFO("appendMaterialFull: index={} textures=(bc={},mr={},n={})",
                 index, out_info.base_color_texture, out_info.metallic_roughness_texture,
                 out_info.normal_texture);
        return index;
    }

}  // namespace Coconut

//
// Created by tanhao on 2026/7/30.
//
// GPU 资源创建: 把 CPU 端场景数据转换成 Vulkan 资源。
//

#include "render_resource.h"

#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/resource/primitives/primitive_mesh.h"

#include <cstring>
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include <glm/gtc/type_ptr.hpp>

// EXR / HDR 解码: 使用 OpenEXR (vcpkg 的 OpenEXR::OpenEXR)。
// OpenEXR 支持全部压缩方式 (含 DWAA/DWAB), 相机线性 float 数据保留完整 HDR 范围。
#include <OpenEXR/ImfRgbaFile.h>
#include <OpenEXR/ImfArray.h>
#include <OpenEXR/ImfInputFile.h>
#include <OpenEXR/ImfHeader.h>
#include <Imath/half.h>

#include "runtime/core/base/asset_path.h"
#include "runtime/core/base/macro.h"
#include "runtime/function/render/interface/rhi.h"
#include "render_mehs.h"

namespace Coconut {


    // 用 OpenEXR 解码 EXR 文件为 RGBA float 数组 (行优先, 从上到下)。
    // OpenEXR 支持全部压缩方式 (NONE/RLE/ZIP/ZIPS/PIZ/PXR24/B44/B44A/DWAA/DWAB),
    // 因此不再需要压缩类型检查。
    // 返回 false 表示解码失败。
    static bool decodeExrToFloatRgba(const std::string& filename,
                                     int& out_width, int& out_height,
                                     std::vector<float>& out_pixels) {
        try {
            Imf::RgbaInputFile file(filename.c_str());
            const Imf::Header& header = file.header();

            const Imath::Box2i data_window = header.dataWindow();
            const int width  = data_window.max.x - data_window.min.x + 1;
            const int height = data_window.max.y - data_window.min.y + 1;

            if (width <= 0 || height <= 0) {
                LOG_ERROR("decodeExrToFloatRgba: invalid EXR size {}x{} '{}'",
                          width, height, filename);
                return false;
            }

            // EXR 的 dataWindow 可能不从 (0,0) 开始; setFrameBuffer 需要指定
            // 像素数据的基址偏移 = -dataWindow.min
            Imf::Array2D<Imf::Rgba> pixels(height, width);
            file.setFrameBuffer(&pixels[0][0] - (data_window.min.x + data_window.min.y * width),
                                1, width);
            file.readPixels(data_window.min.y, data_window.max.y);

            out_width  = width;
            out_height = height;
            out_pixels.assign(static_cast<size_t>(width) * height * 4, 0.0f);

            for (int y = 0; y < height; ++y) {
                for (int x = 0; x < width; ++x) {
                    const Imf::Rgba& p = pixels[y][x];
                    const size_t idx = (static_cast<size_t>(y) * width + x) * 4;
                    out_pixels[idx + 0] = static_cast<float>(p.r);
                    out_pixels[idx + 1] = static_cast<float>(p.g);
                    out_pixels[idx + 2] = static_cast<float>(p.b);
                    out_pixels[idx + 3] = static_cast<float>(p.a);
                }
            }

            return true;
        } catch (const std::exception& e) {
            LOG_ERROR("decodeExrToFloatRgba: '{}' -> {}", filename, e.what());
            return false;
        }
    }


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

                std::vector<AppendedSubMesh> submeshes;
                if (!appendScene(*scene_data, submeshes)) {
                    LOG_ERROR("rebuildGeometryFromRecipes: appendScene failed '{}'",
                              recipe.source_path);
                    continue;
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

    Texture RenderResource::createTextureFromPixels(const unsigned char* pixels, uint32_t width,
                                                    uint32_t height, bool is_srgb) {
        Texture texture;

        vk::ImageCreateInfo image_info{};
        image_info.imageType   = vk::ImageType::e2D;
        image_info.extent      = vk::Extent3D(width, height, 1);
        image_info.mipLevels   = 1;
        image_info.arrayLayers = 1;
        image_info.format      = is_srgb ? vk::Format::eR8G8B8A8Srgb : vk::Format::eR8G8B8A8Unorm;
        image_info.tiling      = vk::ImageTiling::eOptimal;
        image_info.initialLayout = vk::ImageLayout::eUndefined;
        image_info.usage       = vk::ImageUsageFlagBits::eTransferDst | vk::ImageUsageFlagBits::eSampled;
        image_info.sharingMode = vk::SharingMode::eExclusive;
        image_info.samples     = vk::SampleCountFlagBits::e1;

        if (!m_rhi->createImageVMA(image_info, VMA_MEMORY_USAGE_GPU_ONLY, texture._image_,
                                   texture.vmaAllocation)) {
            LOG_ERROR("failed to create texture image");
            return texture;
        }

        // staging buffer -> image
        const vk::DeviceSize image_size = static_cast<vk::DeviceSize>(width) * height * 4;

        vk::Buffer    staging_buffer{nullptr};
        VmaAllocation staging_allocation{nullptr};

        m_rhi->createBufferVMA(image_size, vk::BufferUsageFlagBits::eTransferSrc,
                               VMA_MEMORY_USAGE_CPU_TO_GPU, staging_buffer, staging_allocation);
        m_rhi->mapBufferMemory(staging_allocation, pixels, image_size);

        m_rhi->transitionImageLayout(texture._image_, vk::ImageLayout::eUndefined,
                                     vk::ImageLayout::eTransferDstOptimal, 1, 1);
        m_rhi->copyBufferToImage(staging_buffer, texture._image_, width, height, 1);
        m_rhi->transitionImageLayout(texture._image_, vk::ImageLayout::eTransferDstOptimal,
                                     vk::ImageLayout::eShaderReadOnlyOptimal, 1, 1);

        m_rhi->destroyBuffer(staging_buffer, staging_allocation);

        vk::ImageViewCreateInfo view_info{};
        view_info.viewType                        = vk::ImageViewType::e2D;
        view_info.image                           = texture._image_;
        view_info.format                          = image_info.format;
        view_info.subresourceRange.aspectMask     = vk::ImageAspectFlagBits::eColor;
        view_info.subresourceRange.baseMipLevel   = 0;
        view_info.subresourceRange.levelCount     = 1;
        view_info.subresourceRange.baseArrayLayer = 0;
        view_info.subresourceRange.layerCount     = 1;

        texture._image_view = m_rhi->createImageView(view_info);
        texture._sampler_   = m_rhi->getOrCreateDefaultSampler(Default_Sampler_Linear);

        return texture;
    }

    Texture RenderResource::createTexture(const TextureData& texture_data) {
        if (!texture_data.m_pixels || texture_data.m_width <= 0 || texture_data.m_height <= 0) {
            LOG_ERROR("invalid texture data: {}", texture_data.m_name);
            return Texture{};
        }

        return createTextureFromPixels(texture_data.m_pixels, static_cast<uint32_t>(texture_data.m_width),
                                       static_cast<uint32_t>(texture_data.m_height),
                                       texture_data.m_is_srgb);
    }

    Texture RenderResource::createHdrTextureFromFloatPixels(const float* pixels, uint32_t width,
                                                            uint32_t height) {
        Texture texture;
        if (!pixels || width == 0 || height == 0) {
            return texture;
        }

        // mip 链: 逐级 2x2 box 下采样到 1x1。
        // IBL 漫反射/镜面反射用 textureLod 采样这些 mip:
        //   - 高层 mip 把环境图里的太阳/高亮像素摊平 (近似半球 irradiance), 否则旋转时
        //     面法线扫过亮斑会让整面亮度瞬间暴涨 -> 颜色闪烁;
        //   - 镜面反射按 roughness 选 LOD, 不再永远采样 LOD0 的原始 HDR 像素。
        const uint32_t mip_count =
            static_cast<uint32_t>(std::floor(std::log2(static_cast<float>(std::max(width, height))))) + 1;

        std::vector<std::vector<float>> mip_pixels(mip_count);
        std::vector<uint32_t>           mip_widths(mip_count);
        std::vector<uint32_t>           mip_heights(mip_count);
        mip_pixels[0].assign(pixels, pixels + static_cast<size_t>(width) * height * 4);
        mip_widths[0]  = width;
        mip_heights[0] = height;
        for (uint32_t m = 1; m < mip_count; ++m) {
            const uint32_t pw = mip_widths[m - 1];
            const uint32_t ph = mip_heights[m - 1];
            const uint32_t cw = std::max(1u, pw >> 1);
            const uint32_t ch = std::max(1u, ph >> 1);
            mip_widths[m]  = cw;
            mip_heights[m] = ch;

            const std::vector<float>& src = mip_pixels[m - 1];
            std::vector<float>&       dst = mip_pixels[m];
            dst.resize(static_cast<size_t>(cw) * ch * 4);
            for (uint32_t y = 0; y < ch; ++y) {
                for (uint32_t x = 0; x < cw; ++x) {
                    // 2x2 box 平均; 奇数尺寸 (非 2 的幂) 时边缘重复采样自身
                    const uint32_t sx0 = std::min(x * 2, pw - 1);
                    const uint32_t sx1 = std::min(x * 2 + 1, pw - 1);
                    const uint32_t sy0 = std::min(y * 2, ph - 1);
                    const uint32_t sy1 = std::min(y * 2 + 1, ph - 1);
                    const float* p00 = &src[(static_cast<size_t>(sy0) * pw + sx0) * 4];
                    const float* p10 = &src[(static_cast<size_t>(sy0) * pw + sx1) * 4];
                    const float* p01 = &src[(static_cast<size_t>(sy1) * pw + sx0) * 4];
                    const float* p11 = &src[(static_cast<size_t>(sy1) * pw + sx1) * 4];
                    float*       out = &dst[(static_cast<size_t>(y) * cw + x) * 4];
                    for (int c = 0; c < 4; ++c) {
                        out[c] = 0.25f * (p00[c] + p10[c] + p01[c] + p11[c]);
                    }
                }
            }
        }

        vk::ImageCreateInfo image_info{};
        image_info.imageType     = vk::ImageType::e2D;
        image_info.extent        = vk::Extent3D(width, height, 1);
        image_info.mipLevels     = mip_count;
        image_info.arrayLayers   = 1;
        // 半精度浮点, 线性空间: 保留 HDR 动态范围
        image_info.format        = vk::Format::eR16G16B16A16Sfloat;
        image_info.tiling        = vk::ImageTiling::eOptimal;
        image_info.initialLayout = vk::ImageLayout::eUndefined;
        image_info.usage         = vk::ImageUsageFlagBits::eTransferDst |
                                   vk::ImageUsageFlagBits::eSampled;
        image_info.sharingMode   = vk::SharingMode::eExclusive;
        image_info.samples       = vk::SampleCountFlagBits::e1;

        if (!m_rhi->createImageVMA(image_info, VMA_MEMORY_USAGE_GPU_ONLY, texture._image_,
                                   texture.vmaAllocation)) {
            LOG_ERROR("failed to create HDR texture image");
            return texture;
        }

        // CPU float RGBA -> 半精度 float16 (R16G16B16A16_SFLOAT)
        // 自己实现 float->half, 避免依赖 glm 内部 detail 符号。
        auto float_to_half = [](float f) -> uint16_t {
            uint32_t x;
            std::memcpy(&x, &f, sizeof(x));

            const uint32_t sign     = (x >> 16) & 0x8000u;
            const uint32_t exponent = (x >> 23) & 0xffu;
            uint32_t       mantissa = x & 0x7fffffu;

            if (exponent == 0xffu) {
                // inf / nan
                return static_cast<uint16_t>(sign | 0x7c00u | (mantissa ? 0x200u : 0u));
            }

            const int32_t e = static_cast<int32_t>(exponent) - 127 + 15;
            if (e >= 0x1f) {
                return static_cast<uint16_t>(sign | 0x7c00u);  // overflow -> inf
            }
            if (e <= 0) {
                if (e < -10) {
                    return static_cast<uint16_t>(sign);  // underflow -> 0
                }
                // subnormal
                mantissa |= 0x800000u;
                const uint32_t shift = static_cast<uint32_t>(14 - e);
                return static_cast<uint16_t>(sign | (mantissa >> shift));
            }

            return static_cast<uint16_t>(sign | (static_cast<uint32_t>(e) << 10) |
                                         (mantissa >> 13));
        };

        // 所有 mip 级按顺序打包进同一个 staging buffer (RGBA16F 每纹素 8 字节, 偏移天然 4 字节对齐)
        std::vector<vk::DeviceSize> mip_offsets(mip_count);
        std::vector<uint16_t>       half_data;
        size_t                      total_half_count = 0;
        for (const std::vector<float>& level : mip_pixels) {
            total_half_count += level.size();
        }
        half_data.reserve(total_half_count);
        for (uint32_t m = 0; m < mip_count; ++m) {
            mip_offsets[m] = static_cast<vk::DeviceSize>(half_data.size() * sizeof(uint16_t));
            for (float value : mip_pixels[m]) {
                half_data.push_back(float_to_half(value));
            }
            mip_pixels[m].clear();
            mip_pixels[m].shrink_to_fit();
        }

        const vk::DeviceSize image_size = half_data.size() * sizeof(uint16_t);

        vk::Buffer    staging_buffer{nullptr};
        VmaAllocation staging_allocation{nullptr};

        m_rhi->createBufferVMA(image_size, vk::BufferUsageFlagBits::eTransferSrc,
                               VMA_MEMORY_USAGE_CPU_TO_GPU, staging_buffer, staging_allocation);
        m_rhi->mapBufferMemory(staging_allocation, half_data.data(), image_size);

        m_rhi->transitionImageLayout(texture._image_, vk::ImageLayout::eUndefined,
                                     vk::ImageLayout::eTransferDstOptimal, mip_count, 1);
        for (uint32_t m = 0; m < mip_count; ++m) {
            m_rhi->copyBufferToImageMip(staging_buffer, texture._image_, mip_widths[m],
                                        mip_heights[m], m, mip_offsets[m], 1);
        }
        m_rhi->transitionImageLayout(texture._image_, vk::ImageLayout::eTransferDstOptimal,
                                     vk::ImageLayout::eShaderReadOnlyOptimal, mip_count, 1);

        m_rhi->destroyBuffer(staging_buffer, staging_allocation);

        vk::ImageViewCreateInfo view_info{};
        view_info.viewType                        = vk::ImageViewType::e2D;
        view_info.image                           = texture._image_;
        view_info.format                          = image_info.format;
        view_info.subresourceRange.aspectMask     = vk::ImageAspectFlagBits::eColor;
        view_info.subresourceRange.baseMipLevel   = 0;
        view_info.subresourceRange.levelCount     = mip_count;
        view_info.subresourceRange.baseArrayLayer = 0;
        view_info.subresourceRange.layerCount     = 1;

        texture._image_view = m_rhi->createImageView(view_info);
        texture._sampler_   = m_rhi->getOrCreateDefaultSampler(Default_Sampler_Linear);

        return texture;
    }

    bool RenderResource::loadEnvironmentMap(const std::string& path) {
        if (!m_rhi) {
            LOG_ERROR("loadEnvironmentMap: rhi is null");
            return false;
        }

        const std::string resolved = resolveAssetPath(path);

        int    width = 0, height = 0;
        std::vector<float> float_pixels;

        // OpenEXR 解码: 支持全部压缩 (含 DWAA/DWAB), 保留线性 float 精度
        if (!decodeExrToFloatRgba(resolved, width, height, float_pixels)) {
            LOG_ERROR("loadEnvironmentMap: failed to load '{}'", path);
            return false;
        }

        LOG_INFO("loadEnvironmentMap: loaded '{}' ({}x{})", path, width, height);

        // 旧的入队延迟销毁 (可能仍被在飞帧引用)
        auto& env = m_global_render_resource._environment_map;
        if (env._image_ || env._image_view) {
            m_pending_texture_destroys.push_back(env);
            env = Texture{};
        }

        env = createHdrTextureFromFloatPixels(float_pixels.data(),
                                             static_cast<uint32_t>(width),
                                             static_cast<uint32_t>(height));

        if (!env._image_view) {
            LOG_ERROR("loadEnvironmentMap: failed to upload '{}'", path);
            return false;
        }

        m_global_render_resource._has_environment_map = true;
        m_global_render_resource._environment_map_path = path;
        // 递增代数, 通知 MainCameraPass 重建 lighting descriptor (绑定新贴图)
        ++m_global_render_resource._environment_generation;
        LOG_INFO("loadEnvironmentMap: uploaded '{}' ({}x{}), image={}, view={}, gen={}",
                 path, width, height,
                 static_cast<bool>(env._image_), static_cast<bool>(env._image_view),
                 m_global_render_resource._environment_generation);
        return true;
    }

    void RenderResource::createTextures() {
        auto& scene = m_global_render_resource._scene;

        // 清空旧贴图 vector (避免运行时多次调用累积)。
        // 旧贴图的 image/view 已在 resetGpuGeometry 中销毁。
        m_global_render_resource._textures.clear();
        m_global_render_resource._textures.reserve(scene.textures.size());

        for (const std::shared_ptr<TextureData>& texture_data : scene.textures) {
            if (!texture_data) {
                m_global_render_resource._textures.push_back(Texture{});
                continue;
            }
            m_global_render_resource._textures.push_back(createTexture(*texture_data));
        }

        // 1x1 默认贴图
        const unsigned char white[4]      = {255, 255, 255, 255};
        const unsigned char black[4]      = {0, 0, 0, 255};
        const unsigned char flat_normal[4] = {128, 128, 255, 255};
        // glTF: G = roughness(1.0), B = metallic(0.0)
        const unsigned char metallic_roughness[4] = {255, 255, 0, 255};

        m_global_render_resource._default_white = createTextureFromPixels(white, 1, 1, false);
        m_global_render_resource._default_black = createTextureFromPixels(black, 1, 1, false);
        m_global_render_resource._default_flat_normal =
            createTextureFromPixels(flat_normal, 1, 1, false);
        m_global_render_resource._default_metallic_roughness =
            createTextureFromPixels(metallic_roughness, 1, 1, false);
    }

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

    int32_t RenderResource::loadTextureToPool(const std::string& path, bool is_srgb) {
        if (!m_rhi || path.empty()) {
            return -1;
        }

        const std::string resolved = resolveAssetPath(path);

        // 按扩展名选择解码器:
        //   .exr -> OpenEXR (HDR float, 常用于法线/粗糙度等线性贴图以及环境图)
        //   其余 -> stb_image (PNG/JPG/TGA/BMP...)
        // stb_image 不支持 EXR, 直接给它会报 "unknown image type"。
        const size_t dot = resolved.find_last_of('.');
        std::string  ext = (dot == std::string::npos) ? std::string{} : resolved.substr(dot);
        for (char& c : ext) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }

        Texture tex;

        if (ext == ".exr") {
            // OpenEXR 解码 (支持全部压缩, 含 DWAA/DWAB)
            int width = 0, height = 0;
            std::vector<float> out_pixels;

            if (!decodeExrToFloatRgba(resolved, width, height, out_pixels)) {
                LOG_ERROR("loadTextureToPool: EXR decode failed '{}'", path);
                return -1;
            }

            // 法线/粗糙度等线性贴图: EXR 是 float, 转成 8-bit 后与 stb 路径
            // 使用同一种纹理格式 (R8G8B8A8_UNORM 或 _SRGB), 避免额外的格式分支。
            const size_t pixel_count = static_cast<size_t>(width) * height;
            std::vector<unsigned char> pixels(pixel_count * 4);

            auto linear_to_srgb = [](float c) -> float {
                return (c <= 0.0031308f) ? c * 12.92f
                                         : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
            };

            for (size_t i = 0; i < pixel_count; ++i) {
                const float* src = out_pixels.data() + i * 4;

                float r = src[0], g = src[1], b = src[2], a = src[3];
                if (is_srgb) {
                    r = linear_to_srgb(std::clamp(r, 0.0f, 1.0f));
                    g = linear_to_srgb(std::clamp(g, 0.0f, 1.0f));
                    b = linear_to_srgb(std::clamp(b, 0.0f, 1.0f));
                }

                auto to_u8 = [](float v) -> unsigned char {
                    if (v <= 0.0f) return 0;
                    if (v >= 1.0f) return 255;
                    return static_cast<unsigned char>(v * 255.0f + 0.5f);
                };

                pixels[i * 4 + 0] = to_u8(r);
                pixels[i * 4 + 1] = to_u8(g);
                pixels[i * 4 + 2] = to_u8(b);
                pixels[i * 4 + 3] = to_u8(a);
            }

            tex = createTextureFromPixels(pixels.data(),
                                          static_cast<uint32_t>(width),
                                          static_cast<uint32_t>(height), is_srgb);
            if (!tex._image_view) {
                LOG_ERROR("loadTextureToPool: EXR upload failed '{}'", path);
                return -1;
            }

            LOG_INFO("loadTextureToPool (EXR): '{}' ({}x{}) srgb={}",
                     path, width, height, is_srgb);
        } else {
            int iw = 0, ih = 0, n = 0;
            unsigned char* pixels = stbi_load(resolved.c_str(), &iw, &ih, &n, 4);
            if (!pixels) {
                LOG_ERROR("loadTextureToPool: failed to load '{}' ({}): {}",
                          path, resolved, stbi_failure_reason());
                return -1;
            }

            tex = createTextureFromPixels(pixels, static_cast<uint32_t>(iw),
                                          static_cast<uint32_t>(ih), is_srgb);
            stbi_image_free(pixels);

            if (!tex._image_view) {
                LOG_ERROR("loadTextureToPool: upload failed '{}'", path);
                return -1;
            }

            LOG_INFO("loadTextureToPool: '{}' ({}x{}) srgb={}", path, iw, ih, is_srgb);
        }

        auto& pool = m_global_render_resource._textures;
        pool.push_back(tex);
        const int32_t index = static_cast<int32_t>(pool.size()) - 1;

        LOG_INFO("loadTextureToPool: '{}' -> pool index {}", path, index);
        return index;
    }

    bool RenderResource::setMaterialTexture(int32_t material_index, uint32_t slot,
                                            const std::string& path) {
        auto& materials = m_global_render_resource._materials;
        if (material_index < 0 || material_index >= static_cast<int32_t>(materials.size())) {
            LOG_ERROR("setMaterialTexture: invalid material index {}", material_index);
            return false;
        }

        MaterialRenderResource& material = materials[material_index];

        // 槽位 -> 目标 view 指针
        vk::ImageView* target_view = nullptr;
        switch (slot) {
            case 0: target_view = &material._base_color_view; break;
            case 1: target_view = &material._metallic_roughness_view; break;
            case 2: target_view = &material._normal_view; break;
            case 3: target_view = &material._occlusion_view; break;
            case 4: target_view = &material._emissive_view; break;
            default:
                LOG_ERROR("setMaterialTexture: invalid slot {}", slot);
                return false;
        }

        const auto& defaults = m_global_render_resource;

        if (path.empty()) {
            // 恢复默认 view
            switch (slot) {
                case 0: *target_view = defaults._default_white._image_view; break;
                case 1: *target_view = defaults._default_metallic_roughness._image_view; break;
                case 2: *target_view = defaults._default_flat_normal._image_view; break;
                case 3: *target_view = defaults._default_white._image_view; break;
                case 4: *target_view = defaults._default_black._image_view; break;
            }
        } else {
            // baseColor / emissive 是 sRGB 编码, 其余是线性数据
            const bool is_srgb = (slot == 0 || slot == 4);
            const int32_t tex_index = loadTextureToPool(path, is_srgb);
            if (tex_index < 0) {
                return false;
            }
            *target_view = m_global_render_resource._textures[tex_index]._image_view;
        }

        // 归还旧 descriptor set 到池 (否则反复换纹理会耗尽 pool),
        // 然后置空 -> 下一帧 refreshMaterialDescriptors 重建并绑定新 view。
        // 走延迟销毁队列: 这个 set 可能仍被在飞帧引用。
        if (material._descriptor_set) {
            m_pending_descriptor_set_frees.push_back(material._descriptor_set);
            material._descriptor_set = nullptr;
        }

        LOG_INFO("setMaterialTexture: material {} slot {} -> '{}'", material_index, slot,
                 path.empty() ? "(default)" : path);
        return true;
    }

    void RenderResource::applyTextureSlotsFromComponents() {
        if (!m_rhi) {
            return;
        }

        auto& scene    = m_global_render_resource._render_scene;
        auto& registry = scene.registry();

        // 遍历所有 StaticMeshComponent 的 submesh, 把内嵌材质的贴图路径重新加载到 GPU。
        auto view = registry.view<StaticMeshComponent>();
        for (auto [entity, static_mesh] : view.each()) {
            (void)entity;

            for (SubMesh& sub : static_mesh.submeshes) {
                PBRMaterialComponent& pbr = sub.material;
                if (pbr.material_index < 0) {
                    continue;
                }

                const std::pair<const std::string*, uint32_t> slots[5] = {
                    {&pbr.base_color_texture,         0},
                    {&pbr.metallic_roughness_texture, 1},
                    {&pbr.normal_texture,             2},
                    {&pbr.occlusion_texture,          3},
                    {&pbr.emissive_texture,           4},
                };

                for (const auto& [path, slot] : slots) {
                    // 空字符串 = 沿用 glTF 原始贴图 (appendScene 已绑定)。
                    // "gltf" 是历史版本的占位哨兵 (旧 .cscene 存档里可能残留),
                    // 同样跳过, 否则会被当作文件路径 loadTextureToPool("gltf")
                    // 报 "can't fopen"。
                    if (!path->empty() && *path != "gltf") {
                        setMaterialTexture(pbr.material_index, slot, *path);
                    }
                }
            }
        }

        LOG_INFO("applyTextureSlotsFromComponents: texture slots reapplied");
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

    void RenderResource::destroyTexture(Texture& texture) {
        if (!m_rhi) {
            return;
        }

        // 先解绑再销毁: 释放持久映射的 buffer 前无需 unmap (vmaDestroyBuffer 会处理)
        if (texture._image_view) {
            m_rhi->destroyImageView(texture._image_view);
        }

        if (texture._image_) {
            m_rhi->destroyImage(texture._image_, texture.vmaAllocation);
        }

        // sampler 由 RHI 缓存并复用, 这里不销毁
        texture._sampler_ = nullptr;
        texture.vmaAllocation = nullptr;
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

}






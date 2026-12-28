//
// RenderResource: 贴图 / 环境贴图 (IBL) 上传与换绑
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


    Texture RenderResource::createTextureFromPixels(const unsigned char* pixels, uint32_t width,
                                                    uint32_t height, bool is_srgb) {
        Texture texture;
        if (!pixels || width == 0 || height == 0) {
            return texture;
        }

        // mip 链: 逐级 2x2 box 下采样到 1x1。
        // 没有 mip 级时, 远处或掠射角下的高频图案 (如地板砖缝) 会被欠采样,
        // 产生摩尔纹 (砖缝断裂成斜向的点/线), 因此必须生成完整 mip 链,
        // 配合线性采样器的各向异性过滤使用。
        const uint32_t mip_count =
            static_cast<uint32_t>(std::floor(std::log2(static_cast<float>(std::max(width, height))))) + 1;

        std::vector<std::vector<unsigned char>> mip_pixels(mip_count);
        std::vector<uint32_t>                   mip_widths(mip_count);
        std::vector<uint32_t>                   mip_heights(mip_count);
        mip_pixels[0].assign(pixels, pixels + static_cast<size_t>(width) * height * 4);
        mip_widths[0]  = width;
        mip_heights[0] = height;

        // sRGB 贴图的 mip 下采样需要在线性空间做平均, 否则整体会偏暗
        auto srgb_to_linear = [](float c) -> float {
            return (c <= 0.04045f) ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
        };
        auto linear_to_srgb = [](float c) -> float {
            return (c <= 0.0031308f) ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
        };

        for (uint32_t m = 1; m < mip_count; ++m) {
            const uint32_t pw = mip_widths[m - 1];
            const uint32_t ph = mip_heights[m - 1];
            const uint32_t cw = std::max(1u, pw >> 1);
            const uint32_t ch = std::max(1u, ph >> 1);
            mip_widths[m]  = cw;
            mip_heights[m] = ch;

            const std::vector<unsigned char>& src = mip_pixels[m - 1];
            std::vector<unsigned char>&       dst = mip_pixels[m];
            dst.resize(static_cast<size_t>(cw) * ch * 4);
            for (uint32_t y = 0; y < ch; ++y) {
                for (uint32_t x = 0; x < cw; ++x) {
                    const uint32_t sx0 = std::min(x * 2, pw - 1);
                    const uint32_t sx1 = std::min(x * 2 + 1, pw - 1);
                    const uint32_t sy0 = std::min(y * 2, ph - 1);
                    const uint32_t sy1 = std::min(y * 2 + 1, ph - 1);
                    const unsigned char* p00 = &src[(static_cast<size_t>(sy0) * pw + sx0) * 4];
                    const unsigned char* p10 = &src[(static_cast<size_t>(sy0) * pw + sx1) * 4];
                    const unsigned char* p01 = &src[(static_cast<size_t>(sy1) * pw + sx0) * 4];
                    const unsigned char* p11 = &src[(static_cast<size_t>(sy1) * pw + sx1) * 4];
                    unsigned char*       out = &dst[(static_cast<size_t>(y) * cw + x) * 4];

                    for (int c = 0; c < 3; ++c) {
                        float v = 0.25f * (p00[c] + p10[c] + p01[c] + p11[c]);
                        if (is_srgb) {
                            v = linear_to_srgb(0.25f * (srgb_to_linear(p00[c] / 255.0f) +
                                                        srgb_to_linear(p10[c] / 255.0f) +
                                                        srgb_to_linear(p01[c] / 255.0f) +
                                                        srgb_to_linear(p11[c] / 255.0f))) * 255.0f;
                        }
                        out[c] = static_cast<unsigned char>(std::min(255.0f, std::max(0.0f, std::floor(v + 0.5f))));
                    }
                    // alpha 始终是线性数据, 直接平均
                    const float a = 0.25f * (p00[3] + p10[3] + p01[3] + p11[3]);
                    out[3] = static_cast<unsigned char>(std::min(255.0f, std::max(0.0f, std::floor(a + 0.5f))));
                }
            }
        }

        vk::ImageCreateInfo image_info{};
        image_info.imageType   = vk::ImageType::e2D;
        image_info.extent      = vk::Extent3D(width, height, 1);
        image_info.mipLevels   = mip_count;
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

        // 所有 mip 级打包进同一个 staging buffer (RGBA8 每纹素 4 字节, 偏移天然对齐)
        std::vector<vk::DeviceSize> mip_offsets(mip_count);
        std::vector<unsigned char>  staging_data;
        size_t                      total_bytes = 0;
        for (const std::vector<unsigned char>& level : mip_pixels) {
            total_bytes += level.size();
        }
        staging_data.reserve(total_bytes);
        for (uint32_t m = 0; m < mip_count; ++m) {
            mip_offsets[m] = static_cast<vk::DeviceSize>(staging_data.size());
            staging_data.insert(staging_data.end(), mip_pixels[m].begin(), mip_pixels[m].end());
            mip_pixels[m].clear();
            mip_pixels[m].shrink_to_fit();
        }

        const vk::DeviceSize image_size = static_cast<vk::DeviceSize>(staging_data.size());

        vk::Buffer    staging_buffer{nullptr};
        VmaAllocation staging_allocation{nullptr};

        m_rhi->createBufferVMA(image_size, vk::BufferUsageFlagBits::eTransferSrc,
                               VMA_MEMORY_USAGE_CPU_TO_GPU, staging_buffer, staging_allocation);
        m_rhi->mapBufferMemory(staging_allocation, staging_data.data(), image_size);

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
                        // 按 submesh 单独设置贴图前先脱离共享材质, 避免改到同模型的其它实例
                        pbr.material_index =
                            detachMaterialIfShared(pbr.material_index);
                        setMaterialTexture(pbr.material_index, slot, *path);
                    }
                }
            }
        }

        LOG_INFO("applyTextureSlotsFromComponents: texture slots reapplied");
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

}  // namespace Coconut

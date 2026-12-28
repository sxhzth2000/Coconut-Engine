#include "vulkan_util.h"

#include <algorithm>

#include "runtime/core/base/asset_path.h"

namespace Coconut
{


    uint32_t VulkanUtil::findMemoryType(uint32_t typeFilter, vk::MemoryPropertyFlags properties,
        vk::PhysicalDevice physicalDevice) {
        vk::PhysicalDeviceMemoryProperties memProperties = physicalDevice.getMemoryProperties();

        for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++)
        {
            if ((typeFilter & (1 << i)) && (memProperties.memoryTypes[i].propertyFlags & properties) == properties)
            {
                return i;
            }
        }

        throw std::runtime_error("failed to find suitable memory type!");
    }

    vk::ShaderModule VulkanUtil::createShaderModule(vk::Device device, const std::vector<unsigned char> &shader_code) {
        if (shader_code.size() % sizeof(uint32_t) != 0)
        {
            throw std::runtime_error("Shader code size must be a multiple of 4.");
        }

        vk::ShaderModuleCreateInfo shader_module_create_info{};
        shader_module_create_info.codeSize = shader_code.size();
        shader_module_create_info.pCode    = reinterpret_cast<const uint32_t *>(shader_code.data());

        vk::ShaderModule shader_module;
        try
        {
            device.createShaderModule(&shader_module_create_info, nullptr, &shader_module);
            return shader_module;
        }
        catch (const std::exception &e)
        {
#ifndef NDEBUG
            std::cerr << "Failed to create shader module: " << e.what() << "\nCode size: " << shader_code.size()
                      << " bytes\n";
#else
            (void)e;
            (void)shader_code;
#endif
            throw;
        }
    }

     std::vector<unsigned char> VulkanUtil::readSPVFile(const std::string &filename) {
        const std::string resolved_path = resolveAssetPath(filename);

        std::ifstream file(resolved_path, std::ios::ate | std::ios::binary);

        if (!file.is_open())
        {
#ifndef NDEBUG
            std::cerr << "failed to open shader file: " << resolved_path << std::endl;
#else
            (void)resolved_path;
#endif
            throw std::runtime_error("failed to open file!");
        }

        size_t                     fileSize = (size_t)file.tellg();
        std::vector<unsigned char> buffer(fileSize);

        file.seekg(0);
        file.read(reinterpret_cast<char *>(buffer.data()), fileSize);
        file.close();

        return buffer;
    }

    void VulkanUtil::resetSamplerCache(vk::Device device) {
        // sampler 是 device 的子对象, 必须在 device 销毁前显式 destroy,
        // 否则验证层会报 VUID-vkDestroyDevice-device-05137。
        // 如果 device 已经无效 (初始化失败路径), 只清空句柄即可。
        if (device) {
            try {
                if (m_nearest_sampler) {
                    device.destroySampler(m_nearest_sampler);
                }
                if (m_linear_sampler) {
                    device.destroySampler(m_linear_sampler);
                }
                if (m_shadow_sampler) {
                    device.destroySampler(m_shadow_sampler);
                }
            } catch (const vk::SystemError& err) {
                LOG_WARN("VulkanUtil::resetSamplerCache: {}", err.what());
            }
        }

        m_nearest_sampler = nullptr;
        m_linear_sampler  = nullptr;
        m_shadow_sampler  = nullptr;
    }

    vk::Sampler VulkanUtil::getOrCreateNearestSampler(vk::PhysicalDevice physical_device, vk::Device device) {
        if (m_nearest_sampler == nullptr) {
            vk::SamplerCreateInfo sampler_info{};
            sampler_info.magFilter = vk::Filter::eNearest;
            sampler_info.minFilter = vk::Filter::eNearest;
            sampler_info.mipmapMode = vk::SamplerMipmapMode::eNearest;
            sampler_info.addressModeU = vk::SamplerAddressMode::eRepeat;
            sampler_info.addressModeV = vk::SamplerAddressMode::eRepeat;
            sampler_info.addressModeW = vk::SamplerAddressMode::eRepeat;
            sampler_info.mipLodBias = 0.0f;
            sampler_info.anisotropyEnable = vk::False;
            sampler_info.maxAnisotropy = 1.0f;
            sampler_info.compareEnable = vk::False;
            sampler_info.compareOp = vk::CompareOp::eAlways;
            sampler_info.minLod = 0.0f;
            sampler_info.maxLod = VK_LOD_CLAMP_NONE;
            sampler_info.borderColor = vk::BorderColor::eFloatOpaqueBlack;
            sampler_info.unnormalizedCoordinates = vk::False;

            m_nearest_sampler = device.createSampler(sampler_info);
            return m_nearest_sampler;

        }
        return m_nearest_sampler;
    }

    vk::Sampler VulkanUtil::getOrCreateLinearSampler(vk::PhysicalDevice physical_device, vk::Device device) {

        if (m_linear_sampler == nullptr) {
            // 各向异性过滤: 掠射角下 (如地板) 单个像素覆盖几十个纹素,
            // 仅靠三线性 mip 会过度模糊, 开启各向异性才能保留纹理细节且无走样。
            float max_anisotropy = 1.0f;
            if (physical_device) {
                max_anisotropy = physical_device.getProperties().limits.maxSamplerAnisotropy;
            }
            const bool anisotropic = (max_anisotropy > 1.0f);

            vk::SamplerCreateInfo sampler_info{};
            sampler_info.magFilter = vk::Filter::eLinear;
            sampler_info.minFilter = vk::Filter::eLinear;
            sampler_info.mipmapMode = vk::SamplerMipmapMode::eLinear;
            sampler_info.addressModeU = vk::SamplerAddressMode::eRepeat;
            sampler_info.addressModeV = vk::SamplerAddressMode::eRepeat;
            sampler_info.addressModeW = vk::SamplerAddressMode::eRepeat;
            sampler_info.mipLodBias = 0.0f;
            sampler_info.anisotropyEnable = anisotropic ? vk::True : vk::False;
            sampler_info.maxAnisotropy = anisotropic ? std::min(16.0f, max_anisotropy) : 1.0f;
            sampler_info.compareEnable = vk::False;
            sampler_info.compareOp = vk::CompareOp::eAlways;
            sampler_info.minLod = 0.0f;
            sampler_info.maxLod = vk::LodClampNone;
            sampler_info.borderColor = vk::BorderColor::eFloatOpaqueBlack;
            sampler_info.unnormalizedCoordinates = vk::False;

            m_linear_sampler = device.createSampler(sampler_info);
            return m_linear_sampler;
        }
        return m_linear_sampler;
    }

    vk::Sampler VulkanUtil::getOrCreateShadowSampler(vk::PhysicalDevice physical_device, vk::Device device) {
        if (m_shadow_sampler == nullptr) {
            vk::SamplerCreateInfo sampler_info{};
            // 比较采样器: 用线性过滤让每次 tap 自带 2x2 双线性 PCF,
            // 再配合 shader 里的 5x5 固定核得到平滑的阴影边缘。
            sampler_info.magFilter = vk::Filter::eLinear;
            sampler_info.minFilter = vk::Filter::eLinear;
            sampler_info.mipmapMode = vk::SamplerMipmapMode::eNearest;
            sampler_info.addressModeU = vk::SamplerAddressMode::eClampToEdge;
            sampler_info.addressModeV = vk::SamplerAddressMode::eClampToEdge;
            sampler_info.addressModeW = vk::SamplerAddressMode::eClampToEdge;
            sampler_info.mipLodBias = 0.0f;
            sampler_info.anisotropyEnable = vk::False;
            sampler_info.maxAnisotropy = 1.0f;
            sampler_info.compareEnable = vk::True;
            sampler_info.compareOp = vk::CompareOp::eLessOrEqual;
            sampler_info.minLod = 0.0f;
            sampler_info.maxLod = 0.0f;
            sampler_info.borderColor = vk::BorderColor::eFloatOpaqueBlack;
            sampler_info.unnormalizedCoordinates = vk::False;

            m_shadow_sampler = device.createSampler(sampler_info);
            return m_shadow_sampler;
        }
        return m_shadow_sampler;
    }
} // namespace vkutil
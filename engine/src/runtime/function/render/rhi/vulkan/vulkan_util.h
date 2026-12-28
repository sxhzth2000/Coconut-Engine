
#pragma once

#include <runtime/core/base/macro.h>

#include <fstream>
#include <iostream>
#include <vulkan/vulkan.hpp>

namespace Coconut
{
    class VulkanUtil
    {
        public:
        uint32_t findMemoryType(uint32_t typeFilter, vk::MemoryPropertyFlags properties, vk::PhysicalDevice physicalDevice);

        static vk::ShaderModule createShaderModule(vk::Device device, const std::vector<unsigned char>& shader_code);

        static std::vector<unsigned char> readSPVFile(const std::string& filename);
        static vk::Sampler getOrCreateNearestSampler(vk::PhysicalDevice physical_device, vk::Device device);
        static vk::Sampler getOrCreateLinearSampler(vk::PhysicalDevice physical_device, vk::Device device);
        // 深度比较采样器 (compareEnable=true, compareOp=LessOrEqual), 供阴影贴图硬件 PCF 使用
        static vk::Sampler getOrCreateShadowSampler(vk::PhysicalDevice physical_device, vk::Device device);

        // 销毁并清空 sampler 静态缓存。
        // 必须在 vkDestroyDevice 之前调用, 否则 sampler 会在 device 销毁时
        // 仍未释放 (验证层 VUID-vkDestroyDevice-device-05137)。
        static void resetSamplerCache(vk::Device device);


        private:


        static inline vk::Sampler m_nearest_sampler = nullptr;
        static inline vk::Sampler m_linear_sampler = nullptr;
        static inline vk::Sampler m_shadow_sampler = nullptr;

    };


} // namespace vkutil
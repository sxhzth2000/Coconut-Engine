//
// vulkan_rhi_pipeline.cpp (Vulkan RHI implementation split by responsibility)
//

#include "vulkan_rhi.h"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <set>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/window_system.h"

namespace Coconut {

    bool VulkanRHI::createRenderPass(vk::RenderPassCreateInfo &info, vk::RenderPass &render_pass) {

        vk::Result result = m_device.createRenderPass(&info,nullptr,&render_pass);

        if (result != vk::Result::eSuccess) {
            LOG_ERROR("createRenderPass failed: {}",
                      vk::to_string(result));
            return false;
        }
        return true;
    }


    bool VulkanRHI::createDescriptorSetLayout(const vk::DescriptorSetLayoutCreateInfo &create_info,
        vk::DescriptorSetLayout &set_layout) {

        vk::Result result= m_device.createDescriptorSetLayout(&create_info, nullptr, &set_layout);

        if (result != vk::Result::eSuccess) {
            LOG_ERROR("createDescriptorSetLayout failed: {}",
                      vk::to_string(result));
            return false;
        }
        return true;

    }


    bool VulkanRHI::createPipelineLayout(const vk::PipelineLayoutCreateInfo &info, vk::PipelineLayout &pipeline_layout) {

        vk::Result result =  m_device.createPipelineLayout(&info,nullptr,&pipeline_layout);

        if (result != vk::Result::eSuccess) {
            LOG_ERROR("createPipelineLayout failed: {}",
                      vk::to_string(result));
            return false;
        }
        return true;
    }


    vk::ShaderModule VulkanRHI::createShaderModule(const std::vector<unsigned char> &shader_code) {

        auto result = VulkanUtil::createShaderModule(m_device,shader_code);

        return result;
    }


    void VulkanRHI::destroyShaderModule(vk::ShaderModule& shader_module) {
        if (shader_module && m_device) {
            m_device.destroyShaderModule(shader_module);
            shader_module = nullptr;
        }
    }


    void VulkanRHI::destroyRenderPass(vk::RenderPass& render_pass) {
        if (render_pass && m_device) {
            m_device.destroyRenderPass(render_pass);
            render_pass = nullptr;
        }
    }


    void VulkanRHI::destroyDescriptorSetLayout(vk::DescriptorSetLayout& set_layout) {
        if (set_layout && m_device) {
            m_device.destroyDescriptorSetLayout(set_layout);
            set_layout = nullptr;
        }
    }


    void VulkanRHI::destroyPipelineLayout(vk::PipelineLayout& pipeline_layout) {
        if (pipeline_layout && m_device) {
            m_device.destroyPipelineLayout(pipeline_layout);
            pipeline_layout = nullptr;
        }
    }


    void VulkanRHI::destroyPipeline(vk::Pipeline& pipeline) {
        if (pipeline && m_device) {
            m_device.destroyPipeline(pipeline);
            pipeline = nullptr;
        }
    }


    void VulkanRHI::destroyFramebuffer(vk::Framebuffer& framebuffer) {
        if (framebuffer && m_device) {
            m_device.destroyFramebuffer(framebuffer);
            framebuffer = nullptr;
        }
    }



    bool VulkanRHI::createGraphicsPipeline(
        const vk::GraphicsPipelineCreateInfo& pipeline_create_info,
        vk::Pipeline&                         pipeline)
    {

        pipeline = m_device.createGraphicsPipeline(nullptr, pipeline_create_info).value;

        return true;
    }


    bool VulkanRHI::createFramebuffer(const vk::FramebufferCreateInfo& info, vk::Framebuffer &framebuffer) {

        try {
            framebuffer = m_device.createFramebuffer(info);
            return true;
        } catch (const vk::SystemError& e) {
            // 记录日志 e.what()
            return false;
        }
    }

}  // namespace Coconut

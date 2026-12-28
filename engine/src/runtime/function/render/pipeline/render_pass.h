//
// Created by TanHao on 2026/1/12.
//


#pragma once

#include "render_pass_base.h"
#include "runtime/function/render/resource/render_resource.h"
namespace Coconut {
    class RenderPass:public RenderPassBase{
    public:

        struct VmaBuffer
        {
            vk::Buffer _buffer_;
            VmaAllocation  vmaAllocation;
        };



        struct FramebufferAttachment {
            vk::Image image;
            VmaAllocation allocation;
            vk::ImageView view;
            vk::Format format;
        };

        struct Framebuffer {
            int width;
            int height;
            vk::Framebuffer framebuffer;
            vk::RenderPass render_pass;
            std::vector<FramebufferAttachment> attachments;
        };





        struct Descriptor
        {
            vk::DescriptorSetLayout layout;
            vk::DescriptorSet       descriptor_set;
        };

        struct RenderPipelineBase
        {
            vk::PipelineLayout layout;
            vk::Pipeline       pipeline;
        };

        void init(const RenderPassInitInfo* init_info) override;



        Framebuffer m_framebuffer;
        std::vector<Descriptor>         m_descriptors;
        std::vector<RenderPipelineBase> m_render_pipelines;

        GlobalRenderResource* m_global_render_resource{nullptr};

    };
}
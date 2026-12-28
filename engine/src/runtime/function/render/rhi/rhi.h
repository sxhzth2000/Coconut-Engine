//
// Created by TanHao on 2025/12/23.
//

#pragma once

#include <memory>
#include <vector>

#include <vulkan/vulkan.hpp>
#include <VulkanMemoryAllocator/include/vk_mem_alloc.h>

#include "rhi_struct.h"
#include "runtime/function/render/common/render_type.h"

namespace Coconut {

    class WindowSystem;

    struct RHIInitInfo {
        std::shared_ptr<WindowSystem> window_system;
    };

    class RHI {
    public:
        virtual ~RHI();

        virtual void initialize(RHIInitInfo init_info) = 0;

        virtual void initRenderPipeline() = 0;

        // 等待上一帧结束 + 获取 swapchain image + 开始录制 command buffer
        // 返回 false 表示本帧无法渲染 (swapchain out-of-date / 最小化),
        // 调用方应跳过本帧并视情况重建 swapchain。
        virtual bool prepareContext() = 0;

        // 结束录制 + 提交 + present
        // 返回 false 表示 present 失败或 swapchain 已过期, 调用方应重建。
        virtual bool submitRendering() = 0;

        virtual uint32_t getCurrentFrameIndex() const = 0;
        virtual uint32_t getCurrentSwapchainImageIndex() const = 0;

        // swapchain 重建代数。上层每帧比较该值, 发现变化后重建 image 相关资源
        // (G-Buffer / 深度 / framebuffer / descriptor set)。
        virtual uint32_t getSwapchainGeneration() const = 0;

        // 重建 swapchain (窗口尺寸变化或 out-of-date 时调用)。
        // 成功后 generation 自增; 最小化 (0x0) 或被调用方判定失败时返回 false。
        virtual bool recreateSwapchain() = 0;

        // 上次 acquire/present 是否报告 swapchain 已过期
        virtual bool isSwapchainOutOfDate() const = 0;

        // 等待 GPU 上所有已提交的工作完成
        virtual void waitIdle() = 0;

        /// vulkan pipeline
        virtual bool createImageVMA(vk::ImageCreateInfo &info, VmaMemoryUsage memory_usage, vk::Image &image,
                                    VmaAllocation &allocation) = 0;

        virtual vk::ImageView createImageView(vk::ImageViewCreateInfo &info) = 0;

        virtual SwapChainDesc &getSwapchainInfo() = 0;
        // 每张 swapchain image 有独立的深度缓冲(3 帧缓冲时不能共用)
        virtual DepthImageDesc getDepthImageInfo(uint32_t image_index) = 0;
        virtual vk::CommandBuffer getCurrentCommandBuffer() = 0;

        virtual bool createRenderPass(vk::RenderPassCreateInfo &info, vk::RenderPass &render_pass) = 0;
        virtual void destroyRenderPass(vk::RenderPass &render_pass) = 0;

        virtual bool createDescriptorSetLayout(const vk::DescriptorSetLayoutCreateInfo &create_info,
                                               vk::DescriptorSetLayout &set_layout) = 0;
        virtual void destroyDescriptorSetLayout(vk::DescriptorSetLayout &set_layout) = 0;

        virtual bool createPipelineLayout(const vk::PipelineLayoutCreateInfo &info,
                                          vk::PipelineLayout &pipeline_layout) = 0;
        virtual void destroyPipelineLayout(vk::PipelineLayout &pipeline_layout) = 0;
        virtual vk::ShaderModule createShaderModule(const std::vector<unsigned char> &shader_code) = 0;
        virtual void destroyShaderModule(vk::ShaderModule &shader_module) = 0;
        virtual bool createGraphicsPipeline(const vk::GraphicsPipelineCreateInfo &GraphicsPipelineCreateInfo,
                                            vk::Pipeline &pipeline) = 0;
        virtual void destroyPipeline(vk::Pipeline &pipeline) = 0;
        virtual vk::DescriptorPool getDescriptorPool() = 0;
        virtual bool allocateDescriptorSets(const vk::DescriptorSetAllocateInfo &dst_set_allocate_info,
                                            vk::DescriptorSet &descriptor_set) = 0;

        // 归还 descriptor set 到 pool (需要 pool 带 FREE_DESCRIPTOR_SET 标志)。
        // swapchain 重建时用它回收旧的 lighting set, 避免泄漏。
        virtual void freeDescriptorSets(std::vector<vk::DescriptorSet> &descriptor_sets) = 0;

        virtual void createBufferVMA(vk::DeviceSize size, vk::BufferUsageFlags usage, VmaMemoryUsage memoryUsage,
                                     vk::Buffer &buffer, VmaAllocation &allocation) = 0;
        virtual void destroyBuffer(vk::Buffer &buffer, VmaAllocation &allocation) = 0;

        // 销毁 VMA 分配的 image (同时释放 VmaAllocation)
        virtual void destroyImage(vk::Image &image, VmaAllocation &allocation) = 0;
        // 销毁 image view (image 本身由 destroyImage 负责)
        virtual void destroyImageView(vk::ImageView &image_view) = 0;

        virtual bool createFramebuffer(const vk::FramebufferCreateInfo &info, vk::Framebuffer &framebuffer) = 0;
        virtual void destroyFramebuffer(vk::Framebuffer &framebuffer) = 0;

        virtual void cmdMapMemory(VmaAllocation &allocation, void *pdata) = 0;
        virtual void cmdCopyMemory(VmaAllocation &allocation, void *pdata, size_t offset, size_t date_size) = 0;
        virtual void cmdUnMapMemory(VmaAllocation &allocation) = 0;
        virtual void updateDescriptorSets(const std::vector<vk::WriteDescriptorSet> dst_sets) = 0;

        virtual vk::Sampler getOrCreateDefaultSampler(RHIDefaultSamplerType type) = 0;

        // 持久映射 / 解除映射
        virtual void *mapBuffer(VmaAllocation allocation) = 0;
        virtual void unmapBuffer(VmaAllocation allocation) = 0;
        // 非一致性内存需要手动 flush 才能让 GPU 看到 CPU 写入
        virtual void flushBuffer(VmaAllocation allocation, vk::DeviceSize offset, vk::DeviceSize size) = 0;

        // 一次性 GPU 拷贝命令 (upload 纹理用)
        virtual vk::CommandBuffer beginSingleTimeCommands() = 0;
        virtual void endSingleTimeCommands(vk::CommandBuffer command_buffer) = 0;
        virtual void copyBufferToImage(vk::Buffer buffer, vk::Image image, uint32_t width, uint32_t height,
                                       uint32_t layer_count) = 0;
        // 把 buffer 中 buffer_offset 处的单个 mip 级数据拷贝到 image 的 mip_level 级
        // (mip 链由 CPU 生成后逐级上传, 用于 HDR 环境图的 irradiance/预滤波采样)
        virtual void copyBufferToImageMip(vk::Buffer buffer, vk::Image image, uint32_t width,
                                          uint32_t height, uint32_t mip_level,
                                          vk::DeviceSize buffer_offset,
                                          uint32_t layer_count) = 0;
        virtual void transitionImageLayout(vk::Image image, vk::ImageLayout old_layout,
                                           vk::ImageLayout new_layout, uint32_t mip_levels, uint32_t layer_count) = 0;

        // command buffer
        virtual void cmdBeginRenderPass(vk::CommandBuffer command_buffer,
                                        vk::RenderPassBeginInfo &render_pass_begin_info) = 0;
        virtual void cmdEndRenderPass(vk::CommandBuffer commandBuffer) = 0;
        virtual void cmdSetViewport(vk::CommandBuffer commandBuffer, vk::Viewport viewPort) = 0;
        virtual void cmdSetScissor(vk::CommandBuffer commandBuffer, vk::Rect2D scissor) = 0;
        virtual void cmdBindPipeline(vk::CommandBuffer commandBuffer, vk::PipelineBindPoint bindPoint,
                                     vk::Pipeline pipeline) = 0;
        virtual void cmdBindDescriptorSets(vk::CommandBuffer commandBuffer, vk::PipelineBindPoint bindPoint,
                                           vk::PipelineLayout pipelineLayout, uint32_t firstSet,
                                           uint32_t descriptorSetCount, vk::DescriptorSet descriptorSet,
                                           const std::vector<uint32_t> &dynamicOffsets = {}) = 0;
        virtual void cmdBindVertexBuffers(vk::CommandBuffer commandBuffer, uint32_t firstBinding,
                                          uint32_t bindingCount, vk::Buffer buffer,
                                          vk::DeviceSize offsets) = 0;
        virtual void cmdBindVertexBuffers(vk::CommandBuffer commandBuffer, uint32_t firstBinding,
                                          const std::vector<vk::Buffer> &buffers,
                                          const std::vector<vk::DeviceSize> &offsets) = 0;
        virtual void cmdBindIndexBuffer(vk::CommandBuffer commandBuffer, vk::Buffer, vk::IndexType type) = 0;
        virtual void cmdDrewIndexed(vk::CommandBuffer commandBuffer, uint32_t indexCount, uint32_t instanceCount,
                                    uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance) = 0;

        virtual void cmdDraw(vk::CommandBuffer commandBuffer, uint32_t vertexCount, uint32_t instanceCount,
                             uint32_t firstVertex, uint32_t firstInstance) = 0;

        virtual void mapBufferMemory(VmaAllocation allocation, const void *data, size_t size) = 0;

        std::shared_ptr<WindowSystem> m_window_system;
    };

    inline RHI::~RHI() = default;
}

//
// vulkan_rhi_command.cpp (Vulkan RHI implementation split by responsibility)
//

#include "vulkan_rhi.h"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <set>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/window_system.h"

namespace Coconut {

    void VulkanRHI::createCommandBuffers() {

        vk::CommandBufferAllocateInfo allocateInfo{};
        allocateInfo.commandPool        = m_command_pool;
        allocateInfo.commandBufferCount = static_cast<uint32_t>(k_max_frames_in_flight);
        allocateInfo.level              = vk::CommandBufferLevel::ePrimary;

        m_command_buffers = m_device.allocateCommandBuffers(allocateInfo);
    };


    void VulkanRHI::cmdBeginRenderPass(vk::CommandBuffer command_buffer,vk::RenderPassBeginInfo & render_pass_begin_info) {
        // use inline SubpassContents .   (inline or  SECONDARY)
        command_buffer.beginRenderPass(render_pass_begin_info,vk::SubpassContents::eInline);
    }


    void VulkanRHI::cmdEndRenderPass(vk::CommandBuffer commandBuffer) {
        commandBuffer.endRenderPass();
    }


    void VulkanRHI::cmdSetViewport(vk::CommandBuffer commandBuffer, vk::Viewport viewPort) {
        commandBuffer.setViewport(0,viewPort);
    }


    void VulkanRHI::cmdSetScissor(vk::CommandBuffer commandBuffer, vk::Rect2D scissor) {
        commandBuffer.setScissor(0,scissor);
    }


    void VulkanRHI::cmdBindPipeline(vk::CommandBuffer commandBuffer, vk::PipelineBindPoint bindPoint,
        vk::Pipeline pipeline) {
        commandBuffer.bindPipeline(bindPoint,pipeline);
    }


    void VulkanRHI::cmdBindDescriptorSets(vk::CommandBuffer commandBuffer, vk::PipelineBindPoint bindPoint,
        vk::PipelineLayout pipelineLayout, uint32_t firstSet, uint32_t descriptorSetCount,
        vk::DescriptorSet descriptorSet, const std::vector<uint32_t>& dynamicOffsets ) {
        const std::vector<vk::DescriptorSet> descriptor_sets(descriptorSetCount, descriptorSet);
        commandBuffer.bindDescriptorSets(bindPoint, pipelineLayout, firstSet, descriptor_sets, dynamicOffsets);
    }


    void VulkanRHI::cmdBindVertexBuffers(vk::CommandBuffer commandBuffer,uint32_t firstBinding, uint32_t bindingCount, vk::Buffer buffer, vk::DeviceSize offsets)
    {
        commandBuffer.bindVertexBuffers(firstBinding, bindingCount, &buffer, &offsets);
    }


    void VulkanRHI::cmdBindVertexBuffers(vk::CommandBuffer commandBuffer, uint32_t firstBinding,
        const std::vector<vk::Buffer>& buffers, const std::vector<vk::DeviceSize>& offsets) {
        if (buffers.empty()) {
            return;
        }

        std::vector<vk::DeviceSize> local_offsets = offsets;
        if (local_offsets.size() != buffers.size()) {
            local_offsets.assign(buffers.size(), 0);
        }

        commandBuffer.bindVertexBuffers(firstBinding, buffers, local_offsets);
    }


    void VulkanRHI::cmdBindIndexBuffer(vk::CommandBuffer commandBuffer, vk::Buffer buffer, vk::IndexType type) {
        commandBuffer.bindIndexBuffer(buffer,0,type);


    }


    void VulkanRHI::cmdDrewIndexed(vk::CommandBuffer commandBuffer, uint32_t indexCount, uint32_t instanceCount,
        uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance) {

        commandBuffer.drawIndexed(indexCount,instanceCount,firstIndex,vertexOffset,firstInstance);
    }


    void VulkanRHI::cmdDraw(vk::CommandBuffer commandBuffer, uint32_t vertexCount, uint32_t instanceCount,
                            uint32_t firstVertex, uint32_t firstInstance) {
        commandBuffer.draw(vertexCount, instanceCount, firstVertex, firstInstance);
    }


    vk::CommandBuffer VulkanRHI::beginSingleTimeCommands() {
        vk::CommandBufferAllocateInfo allocate_info{};
        allocate_info.commandPool        = m_command_pool;
        allocate_info.level              = vk::CommandBufferLevel::ePrimary;
        allocate_info.commandBufferCount = 1;

        vk::CommandBuffer command_buffer = m_device.allocateCommandBuffers(allocate_info)[0];

        vk::CommandBufferBeginInfo begin_info{};
        begin_info.flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit;
        command_buffer.begin(begin_info);

        return command_buffer;
    }


    void VulkanRHI::endSingleTimeCommands(vk::CommandBuffer command_buffer) {
        command_buffer.end();

        vk::SubmitInfo submit_info{};
        submit_info.commandBufferCount = 1;
        submit_info.pCommandBuffers    = &command_buffer;

        m_graphics_queue.submit(submit_info);
        m_graphics_queue.waitIdle();

        m_device.freeCommandBuffers(m_command_pool, 1, &command_buffer);
    }


    void VulkanRHI::copyBufferToImage(vk::Buffer buffer, vk::Image image, uint32_t width, uint32_t height,
                                      uint32_t layer_count) {
        vk::CommandBuffer command_buffer = beginSingleTimeCommands();

        vk::BufferImageCopy region{};
        region.bufferOffset      = 0;
        region.bufferRowLength   = 0;
        region.bufferImageHeight = 0;
        region.imageSubresource.aspectMask     = vk::ImageAspectFlagBits::eColor;
        region.imageSubresource.mipLevel       = 0;
        region.imageSubresource.baseArrayLayer = 0;
        region.imageSubresource.layerCount     = layer_count;
        region.imageOffset = vk::Offset3D(0, 0, 0);
        region.imageExtent = vk::Extent3D(width, height, 1);

        command_buffer.copyBufferToImage(buffer, image, vk::ImageLayout::eTransferDstOptimal, 1, &region);

        endSingleTimeCommands(command_buffer);
    }


    void VulkanRHI::copyBufferToImageMip(vk::Buffer buffer, vk::Image image, uint32_t width,
                                         uint32_t height, uint32_t mip_level,
                                         vk::DeviceSize buffer_offset, uint32_t layer_count) {
        vk::CommandBuffer command_buffer = beginSingleTimeCommands();

        vk::BufferImageCopy region{};
        region.bufferOffset      = buffer_offset;
        region.bufferRowLength   = 0;
        region.bufferImageHeight = 0;
        region.imageSubresource.aspectMask     = vk::ImageAspectFlagBits::eColor;
        region.imageSubresource.mipLevel       = mip_level;
        region.imageSubresource.baseArrayLayer = 0;
        region.imageSubresource.layerCount     = layer_count;
        region.imageOffset = vk::Offset3D(0, 0, 0);
        region.imageExtent = vk::Extent3D(width, height, 1);

        command_buffer.copyBufferToImage(buffer, image, vk::ImageLayout::eTransferDstOptimal, 1, &region);

        endSingleTimeCommands(command_buffer);
    }


    void VulkanRHI::transitionImageLayout(vk::Image image, vk::ImageLayout old_layout,
                                          vk::ImageLayout new_layout, uint32_t mip_levels,
                                          uint32_t layer_count) {
        vk::CommandBuffer command_buffer = beginSingleTimeCommands();

        vk::ImageMemoryBarrier barrier{};
        barrier.oldLayout = old_layout;
        barrier.newLayout = new_layout;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange.aspectMask     = vk::ImageAspectFlagBits::eColor;
        barrier.subresourceRange.baseMipLevel   = 0;
        barrier.subresourceRange.levelCount     = mip_levels;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount     = layer_count;

        vk::PipelineStageFlags source_stage      = {};
        vk::PipelineStageFlags destination_stage = {};

        if (old_layout == vk::ImageLayout::eUndefined &&
            new_layout == vk::ImageLayout::eTransferDstOptimal) {
            barrier.srcAccessMask = {};
            barrier.dstAccessMask = vk::AccessFlagBits::eTransferWrite;
            source_stage          = vk::PipelineStageFlagBits::eTopOfPipe;
            destination_stage     = vk::PipelineStageFlagBits::eTransfer;
        } else if (old_layout == vk::ImageLayout::eTransferDstOptimal &&
                   new_layout == vk::ImageLayout::eShaderReadOnlyOptimal) {
            barrier.srcAccessMask = vk::AccessFlagBits::eTransferWrite;
            barrier.dstAccessMask = vk::AccessFlagBits::eShaderRead;
            source_stage          = vk::PipelineStageFlagBits::eTransfer;
            destination_stage     = vk::PipelineStageFlagBits::eFragmentShader;
        } else {
            barrier.srcAccessMask = vk::AccessFlagBits::eMemoryRead | vk::AccessFlagBits::eMemoryWrite;
            barrier.dstAccessMask = vk::AccessFlagBits::eMemoryRead | vk::AccessFlagBits::eMemoryWrite;
            source_stage          = vk::PipelineStageFlagBits::eAllCommands;
            destination_stage     = vk::PipelineStageFlagBits::eAllCommands;
        }

        command_buffer.pipelineBarrier(source_stage, destination_stage, {}, 0, nullptr, 0, nullptr, 1, &barrier);

        endSingleTimeCommands(command_buffer);
    }

}  // namespace Coconut

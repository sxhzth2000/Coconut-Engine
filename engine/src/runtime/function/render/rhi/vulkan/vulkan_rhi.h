//
// Created by TanHao on 2025/12/23.
//

#pragma once

#include <map>
#include <vector>

#include <runtime/function/render/rhi/rhi.h>
#include <runtime/function/render/rhi/rhi_struct.h>
#include <vulkan/vulkan.hpp>

#include "vulkan_rhi_struct.h"
#include "runtime/function/render/common/render_common.h"
#include "runtime/function/render/window_system.h"
#include "VulkanMemoryAllocator/include/vk_mem_alloc.h"

#include "vulkan_util.h"
#include "runtime/function/render/common/render_type.h"

namespace Coconut {

    class VulkanRHI : public RHI {
    public:
        VulkanRHI() = default;

        virtual ~VulkanRHI() override;

        // init vulkan rhi
        virtual void initialize(RHIInitInfo init_info) override;

        // customize my own pipeline
        virtual void initRenderPipeline() override;

        virtual bool prepareContext() override;
        virtual bool submitRendering() override;

        virtual void waitIdle() override;

        virtual uint32_t getCurrentFrameIndex() const override
        {
            return m_current_frame_index;
        }

        virtual uint32_t getCurrentSwapchainImageIndex() const override
        {
            return m_current_swapchain_image_index;
        }

        virtual uint32_t getSwapchainGeneration() const override
        {
            return m_swapchain_generation;
        }

        virtual bool recreateSwapchain() override;

        virtual bool isSwapchainOutOfDate() const override
        {
            return m_swapchain_out_of_date;
        }

        GLFWwindow *m_window{nullptr};

    public:
        // init rhi
        void createInstance();

        void setDebugMessenger();

        void createWindowSurface();

        void initializePhysicalDevice();

        void createLogicalDevice();

        vk::detail::DispatchLoaderDynamic dldi;
        vk::DebugUtilsMessengerEXT m_debug_messenger = nullptr;


        vk::Instance m_instance{nullptr};
        vk::SurfaceKHR m_surface{nullptr};
        vk::PhysicalDevice m_physical_device{nullptr};
        QueueFamilyIndices m_queue_indices;

        vk::Device m_device{nullptr};
        vk::Queue m_present_queue{nullptr};
        vk::Queue m_graphics_queue{nullptr};
        vk::Queue m_compute_queue{nullptr};

        // render pipeline
        void createCommandPool();

        void createCommandBuffers();

        void createDescriptorPool();

        void createSyncPrimitives();

        void createSwapChain();

        void createSwapChainImageViews();

        void createFramebufferImageAndView();

        void createAssetAllocator();

        // 3 帧缓冲: 每帧独立 command buffer / fence / image-available 信号量,
        // G-Buffer 和深度按 swapchain image 分配 (见 MainCameraPass)
        vk::CommandPool m_command_pool{nullptr};
        std::vector<vk::CommandBuffer> m_command_buffers{k_max_frames_in_flight};
        vk::CommandBuffer              m_current_command_buffer;

        vk::DescriptorPool m_descriptor_pool{nullptr};

        vk::SwapchainKHR m_swapchain;
        std::vector<vk::Image> m_swapchain_images;
        vk::Format m_swapchain_image_format{vk::Format::eUndefined};
        std::vector<vk::ImageView> m_swapchain_imageviews;
        vk::Extent2D m_swapchain_extent;
        uint32_t m_current_swapchain_image_index{0};

        // swapchain 重建代数: 每次成功重建自增, 上层据此重建 image 相关资源
        uint32_t m_swapchain_generation{0};
        // acquire/present 是否返回过 out-of-date / suboptimal
        bool     m_swapchain_out_of_date{false};
        // 上次重建后的尺寸, 用于识别"尺寸没变但被 suboptimal 触发"的重建
        vk::Extent2D m_last_reported_extent{};
        // 连续重建但没有尺寸变化的次数, 超过阈值后抑制
        uint32_t m_recreate_without_resize_count{0};
        static constexpr uint32_t k_max_recreate_without_resize = 3;

        uint32_t m_current_frame_index{0};

        vk::Semaphore m_image_available_for_render_semaphores[k_max_frames_in_flight];
        // 每张 swapchain image 一个 "渲染完成" 信号量。
        // 如果所有帧共用一个信号量, present 之后它可能仍被显示引擎占用,
        // 下一帧再次 signal 会触发 VUID-vkQueueSubmit-pSignalSemaphores-00067。
        std::vector<vk::Semaphore> m_image_finished_for_presentation_semaphores;
        vk::Fence     m_is_frame_in_flight_fences[k_max_frames_in_flight];

        uint32_t m_vulkan_api_version{VK_API_VERSION_1_2};
        // asset allocator use VMA library
        VmaAllocator m_assets_allocator{nullptr};

        vk::Viewport m_viewport;
        vk::Rect2D m_scissor;
        SwapChainDesc m_swpachain_desc;


        /////////////////////////////////////////////

        bool checkValidationLayerSupport();

        std::vector<const char *> getRequiredExtensions();

        const std::vector<char const *> m_validation_layers{"VK_LAYER_KHRONOS_validation"};
#ifdef NDEBUG
        // Release 关闭 validation layer: 没有控制台/日志, 也不需要它的性能开销
        bool m_enable_validation_Layers{false};
#else
        bool m_enable_validation_Layers{true};
#endif

        bool isDeviceSuitable(const vk::PhysicalDevice &device);

        QueueFamilyIndices findQueueFamilies();

        SwapChainSupportDetails querySwapChainSupport(vk::PhysicalDevice physical_device);

        vk::SurfaceFormatKHR chooseSwapSurfaceFormat(std::vector<vk::SurfaceFormatKHR> &formats);

        vk::Extent2D chooseSwapExtent(const vk::SurfaceCapabilitiesKHR &capabilities, GLFWwindow *window);

        vk::PresentModeKHR chooseSwapPresentMode(const std::vector<vk::PresentModeKHR> &modes);

        /////////////////////////////////////////////

        // pipeline resource

        /// image
        virtual bool createImageVMA(vk::ImageCreateInfo &info, VmaMemoryUsage memory_usage, vk::Image &image,
                                    VmaAllocation &allocation) override;

        virtual vk::ImageView createImageView(vk::ImageViewCreateInfo &info) override;

        virtual SwapChainDesc &getSwapchainInfo() override;

        virtual DepthImageDesc getDepthImageInfo(uint32_t image_index) override;

        vk::Format findDepthFormat();

        vk::Format findSupportedFormat(const std::vector<vk::Format> &candidates, vk::ImageTiling tiling,
                                       vk::FormatFeatureFlags feature);

        vk::Format m_depth_image_format{vk::Format::eUndefined};

        // 每张 swapchain image 一份深度, 支持多帧并行
        std::vector<vk::Image>       m_depth_images;
        std::vector<vk::ImageView>   m_depth_image_views;
        std::vector<VmaAllocation>   m_depth_allocations;


        virtual bool createRenderPass(vk::RenderPassCreateInfo &info, vk::RenderPass &render_pass) override;
        virtual void destroyRenderPass(vk::RenderPass &render_pass) override;

        virtual bool createDescriptorSetLayout(const vk::DescriptorSetLayoutCreateInfo &create_info,
                                               vk::DescriptorSetLayout &set_layout) override;
        virtual void destroyDescriptorSetLayout(vk::DescriptorSetLayout &set_layout) override;

        virtual bool createPipelineLayout(const vk::PipelineLayoutCreateInfo &info,
                                          vk::PipelineLayout &pipeline_layout) override;
        virtual void destroyPipelineLayout(vk::PipelineLayout &pipeline_layout) override;

        virtual vk::ShaderModule createShaderModule(const std::vector<unsigned char> &shader_code) override;
        virtual void destroyShaderModule(vk::ShaderModule &shader_module) override;

        bool createGraphicsPipeline(const vk::GraphicsPipelineCreateInfo &pipeline_create_info,
                                    vk::Pipeline &pipeline) override;
        virtual void destroyPipeline(vk::Pipeline &pipeline) override;

        vk::DescriptorPool getDescriptorPool() override;

        virtual bool allocateDescriptorSets(const vk::DescriptorSetAllocateInfo &dst_set_allocate_info,
                                            vk::DescriptorSet &descriptor_set) override;

        virtual void freeDescriptorSets(std::vector<vk::DescriptorSet> &descriptor_sets) override;

        virtual void createBufferVMA(vk::DeviceSize size, vk::BufferUsageFlags usage, VmaMemoryUsage memoryUsage,
                                     vk::Buffer &buffer, VmaAllocation &allocation) override;

        virtual void destroyBuffer(vk::Buffer &buffer, VmaAllocation &allocation) override;

        virtual void destroyImage(vk::Image &image, VmaAllocation &allocation) override;
        virtual void destroyImageView(vk::ImageView &image_view) override;

        virtual void cmdMapMemory(VmaAllocation &allocation, void *pdata) override;

        virtual void cmdCopyMemory(VmaAllocation &allocation, void *pdata, size_t offset, size_t date_size) override;

        virtual void cmdUnMapMemory(VmaAllocation &allocation) override;

        virtual void updateDescriptorSets(const std::vector<vk::WriteDescriptorSet> write_dst_sets) override;

        virtual vk::Sampler getOrCreateDefaultSampler(RHIDefaultSamplerType type) override;

        virtual void *mapBuffer(VmaAllocation allocation) override;
        virtual void unmapBuffer(VmaAllocation allocation) override;
        virtual void flushBuffer(VmaAllocation allocation, vk::DeviceSize offset,
                                 vk::DeviceSize size) override;

        virtual vk::CommandBuffer beginSingleTimeCommands() override;
        virtual void endSingleTimeCommands(vk::CommandBuffer command_buffer) override;
        virtual void copyBufferToImage(vk::Buffer buffer, vk::Image image, uint32_t width, uint32_t height,
                                       uint32_t layer_count) override;
        virtual void copyBufferToImageMip(vk::Buffer buffer, vk::Image image, uint32_t width,
                                          uint32_t height, uint32_t mip_level,
                                          vk::DeviceSize buffer_offset,
                                          uint32_t layer_count) override;
        virtual void transitionImageLayout(vk::Image image, vk::ImageLayout old_layout,
                                           vk::ImageLayout new_layout, uint32_t mip_levels,
                                           uint32_t layer_count) override;

        virtual bool createFramebuffer(const vk::FramebufferCreateInfo &info, vk::Framebuffer &framebuffer) override;
        virtual void destroyFramebuffer(vk::Framebuffer &framebuffer) override;

        virtual vk::CommandBuffer getCurrentCommandBuffer() override;

        // command and write command

        // use inline SubpassContents (inline or SECONDARY)
        virtual void cmdBeginRenderPass(vk::CommandBuffer command_buffer,
                                        vk::RenderPassBeginInfo &render_pass_begin_info) override;

        virtual void cmdEndRenderPass(vk::CommandBuffer commandBuffer) override;
        virtual void cmdSetViewport(vk::CommandBuffer commandBuffer, vk::Viewport viewPort) override;
        virtual void cmdSetScissor(vk::CommandBuffer commandBuffer, vk::Rect2D scissor) override;
        virtual void cmdBindPipeline(vk::CommandBuffer commandBuffer, vk::PipelineBindPoint bindPoint,
                                     vk::Pipeline pipeline) override;
        virtual void cmdBindDescriptorSets(vk::CommandBuffer commandBuffer, vk::PipelineBindPoint bindPoint,
                                           vk::PipelineLayout pipelineLayout, uint32_t firstSet,
                                           uint32_t descriptorSetCount, vk::DescriptorSet descriptorSet,
                                           const std::vector<uint32_t> &dynamicOffsets = {}) override;

        virtual void cmdBindVertexBuffers(vk::CommandBuffer commandBuffer, uint32_t firstBinding,
                                          uint32_t bindingCount, vk::Buffer buffer,
                                          vk::DeviceSize offsets) override;
        virtual void cmdBindVertexBuffers(vk::CommandBuffer commandBuffer, uint32_t firstBinding,
                                          const std::vector<vk::Buffer> &buffers,
                                          const std::vector<vk::DeviceSize> &offsets) override;
        virtual void cmdBindIndexBuffer(vk::CommandBuffer commandBuffer, vk::Buffer buffer,
                                        vk::IndexType type) override;
        virtual void cmdDrewIndexed(vk::CommandBuffer commandBuffer, uint32_t indexCount, uint32_t instanceCount,
                                    uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance) override;

        virtual void cmdDraw(vk::CommandBuffer commandBuffer, uint32_t vertexCount, uint32_t instanceCount,
                             uint32_t firstVertex, uint32_t firstInstance) override;

        virtual void mapBufferMemory(VmaAllocation allocation, const void *data, size_t size) override;

    private:
        vk::Sampler m_nearest_sampler = nullptr;
        vk::Sampler m_linear_sampler  = nullptr;
        vk::Sampler m_shadow_sampler  = nullptr;

        std::map<uint32_t, vk::Sampler> m_mipmap_sampler_map;
    };
}

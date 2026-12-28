//
// Created by TanHao on 2025/12/23.
//

#include "vulkan_rhi.h"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <set>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/window_system.h"


#define VMA_IMPLEMENTATION
#include "vulkan_util.h"
#include "VulkanMemoryAllocator/include/vk_mem_alloc.h"

namespace Coconut {
    VulkanRHI::~VulkanRHI() {
        // 资源销毁必须严格按"使用顺序的逆序"进行:
        //   device 级资源 -> descriptor pool -> command pool
        //   -> VMA -> swapchain/surface -> device -> debug messenger -> instance
        //
        // 若上层忘记调用 RenderSystem::destroy(), 这里仍会尽力回收,
        // 但依赖 GLFW 窗口仍然存活的资源 (surface) 需要外部保证顺序。
        if (!m_device) {
            // 初始化中途失败: 只可能残留 instance / surface
            if (m_instance) {
                if (m_surface) {
                    m_instance.destroySurfaceKHR(m_surface);
                    m_surface = nullptr;
                }
                if (m_debug_messenger) {
                    m_instance.destroyDebugUtilsMessengerEXT(m_debug_messenger, nullptr, dldi);
                    m_debug_messenger = nullptr;
                }
                m_instance.destroy();
                m_instance = nullptr;
            }
            return;
        }

        // 1. 等待 GPU 空闲, 之后所有资源都可以安全销毁
        (void)m_device.waitIdle();

        // 2. per-frame 同步对象
        for (uint32_t i = 0; i < k_max_frames_in_flight; ++i) {
            if (m_is_frame_in_flight_fences[i]) {
                m_device.destroyFence(m_is_frame_in_flight_fences[i]);
                m_is_frame_in_flight_fences[i] = nullptr;
            }
            if (m_image_available_for_render_semaphores[i]) {
                m_device.destroySemaphore(m_image_available_for_render_semaphores[i]);
                m_image_available_for_render_semaphores[i] = nullptr;
            }
        }

        // 3. present 信号量 (按 swapchain image 分配)
        for (vk::Semaphore& semaphore : m_image_finished_for_presentation_semaphores) {
            if (semaphore) {
                m_device.destroySemaphore(semaphore);
                semaphore = nullptr;
            }
        }
        m_image_finished_for_presentation_semaphores.clear();

        // 4. sampler 不在这里销毁。
        //
        //    m_nearest_sampler / m_linear_sampler 只是 VulkanUtil 静态缓存的别名
        //    (见 getOrCreateDefaultSampler), 同一个 vk::Sampler 被两份指针共享。
        //    如果在 RHI 析构里销毁, VulkanUtil 的 static 指针会悬空,
        //    下次 initialize (例如编辑器重建) 会复用已销毁的句柄。
        //
        //    sampler 由 VulkanUtil 的静态缓存持有, 生命周期等同于进程;
        //    device 销毁时驱动会回收其上的全部对象, 因此这里显式跳过是安全的。
        //    若要支持 device 重建, 需要给 VulkanUtil 增加 resetDeviceCache()。
        m_nearest_sampler = nullptr;
        m_linear_sampler  = nullptr;
        for (auto& entry : m_mipmap_sampler_map) {
            entry.second = nullptr;
        }
        m_mipmap_sampler_map.clear();

        // 5. 深度图 (本类拥有) —— 必须在 VMA 销毁之前
        for (size_t i = 0; i < m_depth_images.size(); ++i) {
            if (m_depth_image_views[i]) {
                m_device.destroyImageView(m_depth_image_views[i]);
                m_depth_image_views[i] = nullptr;
            }
            if (m_depth_images[i] && m_assets_allocator) {
                vmaDestroyImage(m_assets_allocator, m_depth_images[i], m_depth_allocations[i]);
                m_depth_images[i] = nullptr;
            }
        }
        m_depth_images.clear();
        m_depth_image_views.clear();
        m_depth_allocations.clear();

        // 6. swapchain image view (image 由 swapchain 拥有, 只销毁 view)
        for (vk::ImageView& image_view : m_swapchain_imageviews) {
            if (image_view) {
                m_device.destroyImageView(image_view);
                image_view = nullptr;
            }
        }
        m_swapchain_imageviews.clear();
        m_swapchain_images.clear();

        // 7. swapchain
        if (m_swapchain) {
            m_device.destroySwapchainKHR(m_swapchain);
            m_swapchain = nullptr;
        }

        // 8. descriptor pool / command pool
        if (m_descriptor_pool) {
            m_device.destroyDescriptorPool(m_descriptor_pool);
            m_descriptor_pool = nullptr;
        }
        if (m_command_pool) {
            m_device.destroyCommandPool(m_command_pool);
            m_command_pool = nullptr;
        }
        m_command_buffers.clear();

        // 9. VMA 分配器 —— 必须在所有 VMA 资源销毁之后
        if (m_assets_allocator) {
            vmaDestroyAllocator(m_assets_allocator);
            m_assets_allocator = nullptr;
        }

        // 10. sampler: 销毁并清空 VulkanUtil 的静态缓存
        //
        //     sampler 是 device 的子对象, 如果不显式 destroy,
        //     vkDestroyDevice 时验证层会报 VUID-vkDestroyDevice-device-05137。
        //     (m_nearest_sampler / m_linear_sampler 只是静态缓存的别名, 不重复销毁)
        VulkanUtil::resetSamplerCache(m_device);

        // 11. device
        m_device.destroy();
        m_device = nullptr;

        // 11. surface (依赖 GLFW 窗口, 需在窗口销毁前)
        if (m_surface) {
            m_instance.destroySurfaceKHR(m_surface);
            m_surface = nullptr;
        }

        // 12. debug messenger
        if (m_debug_messenger) {
            m_instance.destroyDebugUtilsMessengerEXT(m_debug_messenger, nullptr, dldi);
            m_debug_messenger = nullptr;
        }

        // 13. instance
        if (m_instance) {
            m_instance.destroy();
            m_instance = nullptr;
        }

        LOG_INFO("VulkanRHI destroyed");
    }

    void VulkanRHI::initialize(RHIInitInfo init_info) {
        {
            LOG_INFO("vulkan_rhi_init!");
            m_window_system=init_info.window_system;
            m_window = m_window_system->getWindow();

            createInstance();
            setDebugMessenger();
            createWindowSurface();
            initializePhysicalDevice();
            createLogicalDevice();
        }

        initRenderPipeline();

    }

    void VulkanRHI::initRenderPipeline() {
        createCommandPool();
        createCommandBuffers();
        createSyncPrimitives();
        createDescriptorPool();
        createSwapChain();
        createSwapChainImageViews();
        createAssetAllocator();
        createFramebufferImageAndView();
    }

    bool VulkanRHI::prepareContext() {
        // 1. 等待当前帧的 fence, 保证 GPU 已经用完上一帧的命令缓冲
        const vk::Result wait_result =
            m_device.waitForFences(1, &m_is_frame_in_flight_fences[m_current_frame_index], vk::True,
                                   UINT64_MAX);
        if (wait_result != vk::Result::eSuccess) {
            LOG_ERROR("waitForFences failed: {}", vk::to_string(wait_result));
            return false;
        }

        // 2. 获取下一张 swapchain image
        uint32_t image_index = 0;
        vk::Result acquire_result = m_device.acquireNextImageKHR(
            m_swapchain, UINT64_MAX, m_image_available_for_render_semaphores[m_current_frame_index],
            vk::Fence(), &image_index);

        // 只有 eErrorOutOfDateKHR 表示图像不可用、必须重建。
        //
        // 注意: eSuboptimalKHR 表示"图像拿到了, 但当前 swapchain 已不理想"
        // (通常是尺寸刚变化)。此时信号量已触发、image 已 acquire,
        // 如果直接返回而不 reset fence, 下一帧 waitForFences 会永久等待 (死锁)。
        // 因此 suboptimal 仍然正常渲染本帧, 只标记让下一帧重建。
        if (acquire_result == vk::Result::eErrorOutOfDateKHR) {
            m_swapchain_out_of_date = true;
            LOG_INFO("acquireNextImage: swapchain out of date, defer to recreate");
            return false;
        }

        if (acquire_result != vk::Result::eSuccess &&
            acquire_result != vk::Result::eSuboptimalKHR) {
            LOG_ERROR("acquireNextImage failed: {}", vk::to_string(acquire_result));
            return false;
        }

        // suboptimal: 本帧照常渲染, 但让下一帧重建以获得更合适的 swapchain
        if (acquire_result == vk::Result::eSuboptimalKHR) {
            m_swapchain_out_of_date = true;
        } else {
            m_swapchain_out_of_date = false;
        }

        m_current_swapchain_image_index = image_index;

        // 3. 只有拿到 image 之后才能 reset fence
        (void)m_device.resetFences(1, &m_is_frame_in_flight_fences[m_current_frame_index]);

        // 4. 开始录制
        m_current_command_buffer = m_command_buffers[m_current_frame_index];
        m_current_command_buffer.reset();
        vk::CommandBufferBeginInfo begin_info{};
        begin_info.flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit;
        m_current_command_buffer.begin(begin_info);

        // 5. 更新 viewport / scissor (pipline 使用动态状态)
        m_viewport = vk::Viewport(0.0f, 0.0f, static_cast<float>(m_swapchain_extent.width),
                                  static_cast<float>(m_swapchain_extent.height), 0.0f, 1.0f);
        m_scissor  = vk::Rect2D(vk::Offset2D(0, 0), m_swapchain_extent);

        return true;
    }

    bool VulkanRHI::checkValidationLayerSupport() {

        // 获取可用的层
        uint32_t layerCount;
        vkEnumerateInstanceLayerProperties(&layerCount, nullptr);

        std::vector<VkLayerProperties> availableLayers(layerCount);
        vkEnumerateInstanceLayerProperties(&layerCount, availableLayers.data());

        std::cout << "=== Available Validation Layers ===" << std::endl;
        for (const auto& layer : availableLayers) {
            std::cout << "  - " << layer.layerName << " ("
                      << layer.description << ")" << std::endl;
        }

        // 检查需要的层
        const std::vector<const char*> validationLayers = {
            "VK_LAYER_KHRONOS_validation"
        };

        std::cout << "\n=== Required Validation Layers ===" << std::endl;
        for (const char* layerName : validationLayers) {
            bool layerFound = false;

            for (const auto& layerProperties : availableLayers) {
                if (strcmp(layerName, layerProperties.layerName) == 0) {
                    layerFound = true;
                    std::cout << "✅ " << layerName << " - FOUND" << std::endl;
                    break;
                }
            }

            if (!layerFound) {
                std::cout << "❌ " << layerName << " - NOT FOUND" << std::endl;
                return false;
            }
        }

        return true;

    }


    std::vector<const char *> VulkanRHI::getRequiredExtensions() {

        if (glfwVulkanSupported()) {
#ifndef NDEBUG
            std::cout << "✅ Vulkan is supported!" << std::endl;
#endif

            // 获取 GLFW 需要的扩展
            uint32_t glfwExtensionCount = 0;
            const char** glfwExtensions = glfwGetRequiredInstanceExtensions(&glfwExtensionCount);

            // 复制到 vector
            std::vector<const char*> extensions(glfwExtensions, glfwExtensions + glfwExtensionCount);


            // macOS 需要额外扩展
#ifdef __APPLE__
            extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
#endif

            // 调试扩展: 只有启用 validation 时才需要 VK_EXT_debug_utils。
            // Release 下 validation 关闭, 不再请求该扩展, 也不创建 debug messenger。
            if (m_enable_validation_Layers) {
                bool debug_utils_available = false;
                try {
                    for (const auto& available : vk::enumerateInstanceExtensionProperties()) {
                        if (std::strcmp(available.extensionName.data(),
                                        VK_EXT_DEBUG_UTILS_EXTENSION_NAME) == 0) {
                            debug_utils_available = true;
                            break;
                        }
                    }
                } catch (const vk::SystemError& err) {
                    LOG_WARN("enumerateInstanceExtensionProperties failed: {}", err.what());
                }

                if (debug_utils_available) {
                    extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
                } else {
                    LOG_WARN("VK_EXT_debug_utils is not available, debug messenger will be disabled");
                }
            }

#ifndef NDEBUG
            for (auto result : extensions) {
                std::cout << result << std::endl;
            }
#endif

            return extensions;
        } else {
            LOG_WARN("glfw: Vulkan is NOT supported");
            return {};
        }

    }

    bool VulkanRHI::isDeviceSuitable(const vk::PhysicalDevice& device)
    {
        auto queueFamilies = device.getQueueFamilyProperties();



        for (const auto& q : queueFamilies)
        {
            if (q.queueFlags & vk::QueueFlagBits::eGraphics)
                return true;
        }

        return false;
    }


    QueueFamilyIndices VulkanRHI::findQueueFamilies() {
        QueueFamilyIndices indices;

        if (!m_physical_device)
            LOG_ERROR("Physical device is NOT valid!");


        auto queueFamilies = m_physical_device.getQueueFamilyProperties();


        for (uint32_t i = 0; i < queueFamilies.size(); ++i)
        {
            const auto& qf = queueFamilies[i];
            if (qf.queueFlags & vk::QueueFlagBits::eGraphics)
            {
                indices.graphics_family = i;
            }
            if (m_physical_device.getSurfaceSupportKHR(i, m_surface))
            {
                indices.present_family = i;
            }
            if (indices.isComplete())
                break;
#ifndef NDEBUG
            std::cout << "QueueFamily[" << i << "]: " << vk::to_string(qf.queueFlags) << " (queues: " << qf.queueCount
                      << ")\n";
#endif
        }

        return indices;
    }

    void VulkanRHI::createInstance() {

        LOG_INFO("");
        if (m_enable_validation_Layers && !checkValidationLayerSupport())
        {
            // 机器上没有 validation layer 时必须关掉, 否则 vkCreateInstance 会失败
            LOG_ERROR("validation layers requested, but not available!");
            m_enable_validation_Layers = false;
        }

        auto extensions= getRequiredExtensions();


        vk::ApplicationInfo app_info{};
        app_info.pApplicationName = "Coconut Engine";
        app_info.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
        app_info.pEngineName = "Coconut Engine";
        app_info.engineVersion = VK_MAKE_VERSION(1, 0, 0);
        // 1.2 已经覆盖本引擎用到的全部特性, 同时兼容 MoltenVK 等平台实现
        app_info.apiVersion = VK_API_VERSION_1_2;

        vk::InstanceCreateInfo instance_create_info{};
        instance_create_info.pApplicationInfo = &app_info;
        instance_create_info.enabledExtensionCount   = static_cast<uint32_t>(extensions.size());
        instance_create_info.ppEnabledExtensionNames = extensions.data();
#ifdef __APPLE__
        instance_create_info.flags |= vk::InstanceCreateFlagBits::eEnumeratePortabilityKHR;
#endif
        if (m_enable_validation_Layers)
        {
            instance_create_info.enabledLayerCount   = static_cast<uint32_t>(m_validation_layers.size());
            instance_create_info.ppEnabledLayerNames = m_validation_layers.data();
        }
        else
        {
            instance_create_info.enabledLayerCount = 0;
            instance_create_info.pNext             = nullptr;
        }

        // create m_vulkan_context._instance
        try
        {
            m_instance = vk::createInstance(instance_create_info);
#ifndef NDEBUG
            // enumerateInstanceExtensionProperties
            std::vector<vk::ExtensionProperties> deviceextensions = vk::enumerateInstanceExtensionProperties();

            std::cout << "Available Vulkan instance extensions:\n";
            for (const auto& ext : deviceextensions)
            {
                std::cout << "\t" << ext.extensionName << std::endl;
            }
#endif
        }
        catch (vk::SystemError& err)
        {
            LOG_ERROR("vk create instance failed: {}", err.what());
            return ;
        }


    }

    // debug callback
    static vk::Bool32 VKAPI_CALL debugCallback(
        vk::DebugUtilsMessageSeverityFlagBitsEXT      messageSeverity,
        vk::DebugUtilsMessageTypeFlagsEXT             messageType,
        const vk::DebugUtilsMessengerCallbackDataEXT* pCallbackData,
        void*                                         pUserData)
    {
#ifndef NDEBUG
        std::cerr << "validation layer: " << pCallbackData->pMessage << std::endl;
#else
        (void)messageSeverity;
        (void)messageType;
        (void)pCallbackData;
        (void)pUserData;
#endif
        return VK_FALSE;
    }


    void VulkanRHI::setDebugMessenger() {
        LOG_INFO("");

        dldi = vk::detail::DispatchLoaderDynamic(m_instance, vkGetInstanceProcAddr);

        if (!m_enable_validation_Layers) {
            return;
        }

        // 扩展没有启用时函数指针为空, 直接调用会访问冲突 (Release 构建曾经因此崩溃)
        if (dldi.vkCreateDebugUtilsMessengerEXT == nullptr) {
            LOG_WARN("VK_EXT_debug_utils is not enabled, skip debug messenger");
            return;
        }

        try {
            vk::DebugUtilsMessengerCreateInfoEXT debug_createInfo{};
            debug_createInfo.messageSeverity =
                vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning |
                vk::DebugUtilsMessageSeverityFlagBitsEXT::eError;
            debug_createInfo.messageType = vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation
                                           | vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance
                                           | vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral;
            debug_createInfo.pUserData       = nullptr;
            debug_createInfo.pfnUserCallback = debugCallback;

            m_debug_messenger = m_instance.createDebugUtilsMessengerEXT(debug_createInfo, nullptr, dldi);

            if (!m_debug_messenger)
            {
                LOG_ERROR("failed to set up debug messenger!");
            }
        } catch (const vk::SystemError& err) {
            LOG_ERROR("failed to create debug messenger: {}", err.what());
        }
    }

    void VulkanRHI::createWindowSurface() {
        LOG_INFO("");
        VkResult result = glfwCreateWindowSurface(m_instance, m_window, nullptr, (VkSurfaceKHR*)&m_surface);

        if (result != VK_SUCCESS)
        {
            LOG_ERROR("glfwCreateWindowSurface failed!");
        }
    }

    void VulkanRHI::initializePhysicalDevice() {
        LOG_INFO("");

        std::vector<vk::PhysicalDevice> devices = m_instance.enumeratePhysicalDevices();
        if (devices.empty())
        {
            throw std::runtime_error("No GPUs with Vulkan support found.");
        }

        std::vector<std::pair<int, vk::PhysicalDevice>> ranked_physical_devices;
#ifndef NDEBUG
        std::cout << "Available Vulkan Physical Devices:\n";
#endif
        for (const auto& device : devices)
        {
            vk::PhysicalDeviceProperties properties = device.getProperties();
            std::string                  deviceType;
            int                          score = 0;
            switch (properties.deviceType)
            {
                case vk::PhysicalDeviceType::eIntegratedGpu:
                    deviceType = "Integrated GPU";
                    score += 100;
                    break;

                case vk::PhysicalDeviceType::eDiscreteGpu:
                    deviceType = "Discrete GPU";
                    score += 1000;
                    break;
                case vk::PhysicalDeviceType::eVirtualGpu:
                    deviceType = "Virtual GPU";
                    break;
                case vk::PhysicalDeviceType::eCpu:
                    deviceType = "CPU";
                    break;
                default:
                    deviceType = "Other";
                    break;
            }
            ranked_physical_devices.push_back({score, device});
#ifndef NDEBUG
            std::cout << "\t- " << properties.deviceName << " [" << deviceType << "]\n";
#endif
        }

        // rank device
        std::sort(
            ranked_physical_devices.begin(),
            ranked_physical_devices.end(),
            [](const auto &a, const auto& b) {
                return a.first > b.first;
            });
        for (const auto& device : ranked_physical_devices)
        {
            if (isDeviceSuitable(device.second))
            {
                m_physical_device = device.second;
                break;
            }
        }

        if (!m_physical_device)
            LOG_ERROR("failed to find a suitable GPU!");



    }

    void VulkanRHI::createLogicalDevice() {

        LOG_INFO("");
        m_queue_indices = findQueueFamilies();
        std::vector<vk::DeviceQueueCreateInfo> queueCreateInfos;

        std::set<uint32_t> uniqueFamilies = {
            m_queue_indices.graphics_family.value(), m_queue_indices.present_family.value()};

        float queuePriority = 1.0f;
        for (uint32_t family : uniqueFamilies)
        {
            vk::DeviceQueueCreateInfo queueInfo{};
            queueInfo.queueFamilyIndex = family;
            queueInfo.queueCount       = 1;
            queueInfo.pQueuePriorities = &queuePriority;

            queueCreateInfos.push_back(queueInfo);
        }

        std::vector<const char*> deviceExtensions = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};

#ifdef __APPLE__
        deviceExtensions.push_back("VK_KHR_portability_subset");
#endif
        vk::PhysicalDeviceFeatures deviceFeatures{};
        deviceFeatures.samplerAnisotropy = vk::True;

        vk::DeviceCreateInfo deviceCreateInfo;
        deviceCreateInfo.queueCreateInfoCount    = static_cast<uint32_t>(queueCreateInfos.size());
        deviceCreateInfo.pQueueCreateInfos       = queueCreateInfos.data();
        deviceCreateInfo.pEnabledFeatures        = &deviceFeatures;
        deviceCreateInfo.enabledExtensionCount   = static_cast<uint32_t>(deviceExtensions.size());
        deviceCreateInfo.ppEnabledExtensionNames = deviceExtensions.data();

        m_device = m_physical_device.createDevice(deviceCreateInfo);

        m_graphics_queue = m_device.getQueue(m_queue_indices.graphics_family.value(), 0);
        m_present_queue  = m_device.getQueue(m_queue_indices.present_family.value(), 0);


        m_depth_image_format = findDepthFormat();
    }

    void VulkanRHI::createCommandPool() {
        vk::CommandPoolCreateInfo createInfo;
        createInfo.queueFamilyIndex = m_queue_indices.graphics_family.value();
        createInfo.flags            = vk::CommandPoolCreateFlagBits::eResetCommandBuffer;

        m_command_pool = m_device.createCommandPool(createInfo);
    }

    void VulkanRHI::createCommandBuffers() {

        vk::CommandBufferAllocateInfo allocateInfo{};
        allocateInfo.commandPool        = m_command_pool;
        allocateInfo.commandBufferCount = static_cast<uint32_t>(k_max_frames_in_flight);
        allocateInfo.level              = vk::CommandBufferLevel::ePrimary;

        m_command_buffers = m_device.allocateCommandBuffers(allocateInfo);
    };
    void VulkanRHI::createDescriptorPool() {
        {
            // 容量按"多次重建"留足:
            //   - 每张 swapchain image 一个 deferred lighting set (4 个 input attachment)
            //   - 每个材质一个 set (1 UBO + 5 combined image sampler)
            std::vector<vk::DescriptorPoolSize> pool_size{
                {vk::DescriptorType::eUniformBuffer, 64},
                {vk::DescriptorType::eStorageBuffer, 32},
                {vk::DescriptorType::eStorageBufferDynamic, 32},
                {vk::DescriptorType::eCombinedImageSampler, 256},
                {vk::DescriptorType::eInputAttachment, 64}};

            vk::DescriptorPoolCreateInfo main_pool_createInfo{};
            main_pool_createInfo.pPoolSizes    = pool_size.data();
            main_pool_createInfo.poolSizeCount = pool_size.size();
            main_pool_createInfo.maxSets       = 256;

            // 必须带 FREE_DESCRIPTOR_SET: swapchain 重建时需要归还旧的
            // lighting descriptor set, 否则每次重建都会泄漏, 若干次后分配失败,
            // 后续 updateDescriptorSets 会写无效句柄导致崩溃。
            main_pool_createInfo.flags = vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet;

            m_descriptor_pool = m_device.createDescriptorPool(main_pool_createInfo);
        }
    }

    void VulkanRHI::createSyncPrimitives() {

        vk::SemaphoreCreateInfo semaphoreInfo;
        vk::FenceCreateInfo     fenceInfo{};
        fenceInfo.flags = vk::FenceCreateFlagBits::eSignaled;

        for (size_t i = 0; i < k_max_frames_in_flight; i++)
        {
            m_image_available_for_render_semaphores[i] =
                m_device.createSemaphore(semaphoreInfo);
            m_is_frame_in_flight_fences[i] = m_device.createFence(fenceInfo);
        }

        // 注意: m_image_finished_for_presentation_semaphores 需要 swapchain image
        // 数量, 在 createSwapChainImageViews() 中创建。
    }

    void VulkanRHI::createSwapChain() {
        auto support       = querySwapChainSupport(m_physical_device);
        auto surfaceFormat = chooseSwapSurfaceFormat(support.formats);
        auto presentMode   = chooseSwapPresentMode(support.presentModes);
        auto extent        = chooseSwapExtent(support.capabilities, m_window);

        LOG_INFO(
            "minImageCount:{0},maxImageCount:{1}",
            support.capabilities.minImageCount,
            support.capabilities.maxImageCount)

        uint32_t imageCount = support.capabilities.minImageCount + 1;

        if (support.capabilities.maxImageCount > 0 && imageCount > support.capabilities.maxImageCount)
        {
            imageCount = support.capabilities.maxImageCount;
        }

        vk::SwapchainCreateInfoKHR createInfo;
        createInfo.surface          = m_surface;
        createInfo.minImageCount    = imageCount;
        createInfo.imageFormat      = surfaceFormat.format;
        createInfo.imageColorSpace  = surfaceFormat.colorSpace;
        createInfo.imageExtent      = extent;
        createInfo.imageArrayLayers = 1;
        createInfo.imageUsage       = vk::ImageUsageFlagBits::eColorAttachment;

#ifndef NDEBUG
        std::cout << "SwapChainImageCount: " << imageCount << "\n";
#endif

        uint32_t queueFamilyIndices[] = {
            m_queue_indices.graphics_family.value(), m_queue_indices.present_family.value()};

        if (m_queue_indices.graphics_family != m_queue_indices.present_family)
        {
            createInfo.imageSharingMode      = vk::SharingMode::eConcurrent;
            createInfo.queueFamilyIndexCount = 2;
            createInfo.pQueueFamilyIndices   = queueFamilyIndices;
        }
        else
        {
            createInfo.imageSharingMode = vk::SharingMode::eExclusive;
        }

        createInfo.preTransform   = support.capabilities.currentTransform;
        createInfo.compositeAlpha = vk::CompositeAlphaFlagBitsKHR::eOpaque;
        createInfo.presentMode    = presentMode;
        createInfo.clipped        = true;
        createInfo.oldSwapchain   = nullptr;

        m_swapchain = m_device.createSwapchainKHR(createInfo);

        m_swapchain_image_format = surfaceFormat.format;
        m_swapchain_extent       = extent;

        // 初始化时同步基准尺寸, 避免首次 resize 被误判为"尺寸未变"
        m_last_reported_extent = extent;

        LOG_INFO("present mode: {}, swapchain images: {}", vk::to_string(presentMode), imageCount);

        // 动态 viewport / scissor 的初始值, 之后每帧在 prepareContext 中刷新
        m_viewport = vk::Viewport(0.0f, 0.0f, static_cast<float>(m_swapchain_extent.width),
                                  static_cast<float>(m_swapchain_extent.height), 0.0f, 1.0f);
        m_scissor  = vk::Rect2D(vk::Offset2D(0, 0), m_swapchain_extent);

        LOG_INFO("m_swapchain_image_format:{}  extent:{}x{}", to_string(m_swapchain_image_format),
                 m_swapchain_extent.width, m_swapchain_extent.height);

    }

    SwapChainDesc& VulkanRHI::getSwapchainInfo() {

        m_swpachain_desc.image_format = m_swapchain_image_format;
        m_swpachain_desc.extent = m_swapchain_extent;
        m_swpachain_desc.viewport = m_viewport;
        m_swpachain_desc.scissor = m_scissor;
        m_swpachain_desc.image_views = m_swapchain_imageviews;

        return m_swpachain_desc;
    }

    DepthImageDesc VulkanRHI::getDepthImageInfo(uint32_t image_index) {
        DepthImageDesc desc;
        desc.depth_format = m_depth_image_format;

        if (image_index < m_depth_images.size()) {
            desc.depth_image      = m_depth_images[image_index];
            desc.depth_image_view = m_depth_image_views[image_index];
        }

        return desc;
    }

    vk::Format VulkanRHI::findDepthFormat() {
        return findSupportedFormat({vk::Format::eD32Sfloat,vk::Format::eD32SfloatS8Uint,vk::Format::eD24UnormS8Uint},
                                vk::ImageTiling::eOptimal,
                                vk::FormatFeatureFlagBits::eDepthStencilAttachment);
    }

    vk::Format VulkanRHI::findSupportedFormat(const std::vector<vk::Format> &candidates, vk::ImageTiling tiling,
        vk::FormatFeatureFlags feature) {

        for (vk::Format format : candidates) {
            vk::FormatProperties props;
            m_physical_device.getFormatProperties(format, &props);

            if (tiling == vk::ImageTiling::eLinear&&(props.linearTilingFeatures & feature)==feature) {
                return format;
            }
            else if (tiling == vk::ImageTiling::eOptimal&&(props.optimalTilingFeatures&feature)==feature) {
                return format;
            }
        }
        LOG_ERROR("Failed to find supported depth format!");
        return vk::Format::eUndefined;
    }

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

    void VulkanRHI::createSwapChainImageViews() {

        uint32_t image_count = 0;
        vk::Result count_result = m_device.getSwapchainImagesKHR(m_swapchain, &image_count, nullptr);
        if (count_result != vk::Result::eSuccess || image_count == 0)
        {
            LOG_ERROR("swapchain image count is 0!");
            return;
        }

        m_swapchain_images.resize(image_count);
        auto result = m_device.getSwapchainImagesKHR(m_swapchain, &image_count, m_swapchain_images.data());

        if (result != vk::Result::eSuccess)
        {
            LOG_ERROR("failed to get swapchain images!");
            return;
        }

        m_swapchain_imageviews.resize(image_count);

        for (uint32_t i = 0; i < image_count; i++)
        {
            vk::ImageViewCreateInfo createInfo{};
            createInfo.image      = m_swapchain_images[i];
            createInfo.viewType   = vk::ImageViewType::e2D;
            createInfo.format     = m_swapchain_image_format; // 和 swapchain 格式一致
            createInfo.components = {
                vk::ComponentSwizzle::eIdentity,
                vk::ComponentSwizzle::eIdentity,
                vk::ComponentSwizzle::eIdentity,
                vk::ComponentSwizzle::eIdentity};
            createInfo.subresourceRange.aspectMask     = vk::ImageAspectFlagBits::eColor;
            createInfo.subresourceRange.baseMipLevel   = 0;
            createInfo.subresourceRange.levelCount     = 1;
            createInfo.subresourceRange.baseArrayLayer = 0;
            createInfo.subresourceRange.layerCount     = 1;
            m_swapchain_imageviews[i]                  = m_device.createImageView(createInfo);
        }

        // 每张 image 一个 present 信号量 (避免复用正在被显示引擎占用的信号量)
        vk::SemaphoreCreateInfo semaphore_create_info{};
        m_image_finished_for_presentation_semaphores.resize(image_count);
        for (uint32_t i = 0; i < image_count; i++)
        {
            m_image_finished_for_presentation_semaphores[i] =
                m_device.createSemaphore(semaphore_create_info);
        }

        LOG_INFO("swapchain image views created: {}", m_swapchain_imageviews.size());
    }

    bool VulkanRHI::recreateSwapchain() {

        // 最小化时 framebuffer 为 0x0, 创建 swapchain 会失败, 直接跳过
        vk::Extent2D new_extent{};
        {
            auto support = querySwapChainSupport(m_physical_device);
            if (support.capabilities.currentExtent.width != UINT32_MAX) {
                new_extent = support.capabilities.currentExtent;
            } else {
                int width = 0, height = 0;
                if (m_window) {
                    glfwGetFramebufferSize(m_window, &width, &height);
                }
                if (width == 0 || height == 0) {
                    LOG_INFO("recreateSwapchain skipped: window minimized (0x0)");
                    return false;
                }
                new_extent = vk::Extent2D(
                    std::clamp(static_cast<uint32_t>(width), support.capabilities.minImageExtent.width,
                               support.capabilities.maxImageExtent.width),
                    std::clamp(static_cast<uint32_t>(height), support.capabilities.minImageExtent.height,
                               support.capabilities.maxImageExtent.height));
            }

            if (new_extent.width == 0 || new_extent.height == 0) {
                LOG_INFO("recreateSwapchain skipped: zero extent");
                return false;
            }
        }

        // 1. GPU 与队列必须完全空闲: 旧 swapchain 的 image 可能仍在被读取
        (void)m_device.waitIdle();

        LOG_INFO("recreateSwapchain: {}x{} -> {}x{}", m_swapchain_extent.width,
                 m_swapchain_extent.height, new_extent.width, new_extent.height);

        // 2. 销毁 image 相关资源 (上层会在 generation 变化后重建 G-Buffer/深度等)
        for (vk::ImageView& image_view : m_swapchain_imageviews) {
            if (image_view) {
                m_device.destroyImageView(image_view);
                image_view = nullptr;
            }
        }
        m_swapchain_imageviews.clear();
        m_swapchain_images.clear();

        // present 信号量数量绑定 image 数量, 一并重建
        for (vk::Semaphore& semaphore : m_image_finished_for_presentation_semaphores) {
            if (semaphore) {
                m_device.destroySemaphore(semaphore);
                semaphore = nullptr;
            }
        }
        m_image_finished_for_presentation_semaphores.clear();

        // 深度图也按 image 分配, 一起销毁 (上层会重建)
        for (size_t i = 0; i < m_depth_images.size(); ++i) {
            if (i < m_depth_image_views.size() && m_depth_image_views[i]) {
                m_device.destroyImageView(m_depth_image_views[i]);
                m_depth_image_views[i] = nullptr;
            }
            if (m_depth_images[i] && m_assets_allocator) {
                vmaDestroyImage(m_assets_allocator, m_depth_images[i],
                                i < m_depth_allocations.size() ? m_depth_allocations[i] : nullptr);
                m_depth_images[i] = nullptr;
            }
        }
        m_depth_images.clear();
        m_depth_image_views.clear();
        m_depth_allocations.clear();

        // 3. 销毁旧 swapchain
        if (m_swapchain) {
            m_device.destroySwapchainKHR(m_swapchain);
            m_swapchain = nullptr;
        }

        // 4. 重建 swapchain + image view + 深度
        createSwapChain();
        createSwapChainImageViews();
        createFramebufferImageAndView();

        if (!m_swapchain || m_swapchain_imageviews.empty()) {
            LOG_ERROR("recreateSwapchain failed: swapchain or image views are empty");
            m_swapchain_out_of_date = true;
            return false;
        }

        // 5. generation 自增, 通知上层重建 image 相关资源
        ++m_swapchain_generation;
        m_swapchain_out_of_date = false;

        // 6. 记录本次尺寸。如果重建后尺寸没有变化, 说明是 suboptimal 引起的
        //    (部分驱动在尺寸稳定后仍会返回 suboptimal)。
        //    这种情况下连续重建是无意义的, 用计数器限制频率。
        const bool extent_changed = (new_extent.width  != m_last_reported_extent.width ||
                                     new_extent.height != m_last_reported_extent.height);

        if (extent_changed) {
            m_last_reported_extent          = new_extent;
            m_recreate_without_resize_count = 0;
        } else {
            ++m_recreate_without_resize_count;
            if (m_recreate_without_resize_count > k_max_recreate_without_resize) {
                LOG_WARN("swapchain recreated {} times without extent change; "
                         "suppressing suboptimal-driven recreation",
                         m_recreate_without_resize_count);
                m_swapchain_out_of_date = false;  // 停止连锁重建
            }
        }

        // acquire 与 swapchain image 不同步, 重置到 0 避免越界
        m_current_swapchain_image_index = 0;
        m_current_frame_index           = 0;

        LOG_INFO("recreateSwapchain done: {}x{}, images={}, generation={}",
                 m_swapchain_extent.width, m_swapchain_extent.height,
                 m_swapchain_imageviews.size(), m_swapchain_generation);

        return true;
    }

    void VulkanRHI::createFramebufferImageAndView() {

        // 3 帧缓冲: 每张 swapchain image 一份独立深度, 避免多帧互相覆盖
        const size_t image_count = m_swapchain_imageviews.size();
        if (image_count == 0) {
            LOG_ERROR("createFramebufferImageAndView: swapchain has no images");
            return;
        }

        m_depth_images.resize(image_count);
        m_depth_image_views.resize(image_count);
        m_depth_allocations.resize(image_count);

        for (size_t i = 0; i < image_count; ++i) {
            vk::ImageCreateInfo info{};
            info.imageType = vk::ImageType::e2D;
            info.extent.width = getSwapchainInfo().extent.width;
            info.extent.height = getSwapchainInfo().extent.height;
            info.extent.depth = 1;
            info.mipLevels = 1;
            info.arrayLayers = 1;
            info.format = m_depth_image_format;
            info.tiling = vk::ImageTiling::eOptimal;
            info.initialLayout = vk::ImageLayout::eUndefined;
            info.usage = vk::ImageUsageFlagBits::eDepthStencilAttachment |
                         vk::ImageUsageFlagBits::eInputAttachment |
                         vk::ImageUsageFlagBits::eTransferSrc;
            info.sharingMode = vk::SharingMode::eExclusive;
            info.samples = vk::SampleCountFlagBits::e1;
            info.flags = {};

            if (!createImageVMA(info, VMA_MEMORY_USAGE_GPU_ONLY, m_depth_images[i],
                                m_depth_allocations[i])) {
                LOG_ERROR("failed to create depth image: {}", i);
                continue;
            }

            vk::ImageViewCreateInfo view_info{};
            view_info.viewType = vk::ImageViewType::e2D;
            view_info.image = m_depth_images[i];
            view_info.format = m_depth_image_format;
            view_info.subresourceRange.aspectMask = vk::ImageAspectFlagBits::eDepth;
            view_info.subresourceRange.baseMipLevel = 0;
            view_info.subresourceRange.levelCount = 1;
            view_info.subresourceRange.baseArrayLayer = 0;
            view_info.subresourceRange.layerCount = 1;

            m_depth_image_views[i] = createImageView(view_info);
        }

        LOG_INFO("depth images created: {}", image_count);
    }

    void VulkanRHI::createAssetAllocator() {
        LOG_INFO("");
        VmaVulkanFunctions vulkanFunctions    = {};
        vulkanFunctions.vkGetInstanceProcAddr = &vkGetInstanceProcAddr;
        vulkanFunctions.vkGetDeviceProcAddr   = &vkGetDeviceProcAddr;

        VmaAllocatorCreateInfo allocatorCreateInfo = {};
        allocatorCreateInfo.vulkanApiVersion       = m_vulkan_api_version;
        allocatorCreateInfo.physicalDevice         = m_physical_device;
        allocatorCreateInfo.device                 = m_device;
        allocatorCreateInfo.instance               = m_instance;
        allocatorCreateInfo.pVulkanFunctions       = &vulkanFunctions;

        vmaCreateAllocator(&allocatorCreateInfo, &m_assets_allocator);
    }

    SwapChainSupportDetails VulkanRHI::querySwapChainSupport(vk::PhysicalDevice physical_device) {
        SwapChainSupportDetails details_result;

        // capabilities
        details_result.capabilities = physical_device.getSurfaceCapabilitiesKHR(m_surface);

        // formats
        details_result.formats = physical_device.getSurfaceFormatsKHR(m_surface);

        // present modes
        details_result.presentModes = physical_device.getSurfacePresentModesKHR(m_surface);

        return details_result;
    }

    vk::SurfaceFormatKHR VulkanRHI::chooseSwapSurfaceFormat(std::vector<vk::SurfaceFormatKHR> &formats) {

        for (const auto& format : formats)
        {
            if (format.format == vk::Format::eB8G8R8A8Srgb && format.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear)
            {
                return format;
            }
        }
        return formats[0];
    }

    vk::Extent2D VulkanRHI::chooseSwapExtent(const vk::SurfaceCapabilitiesKHR &capabilities, GLFWwindow *window) {
        if (capabilities.currentExtent.width != UINT32_MAX)
        {
            return capabilities.currentExtent;
        }
        else
        {
            int width, height;
            glfwGetFramebufferSize(window, &width, &height);
            vk::Extent2D actualExtent = {static_cast<uint32_t>(width), static_cast<uint32_t>(height)};

            actualExtent.width =
                std::clamp(actualExtent.width, capabilities.minImageExtent.width, capabilities.maxImageExtent.width);
            actualExtent.height =
                std::clamp(actualExtent.height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height);
            return actualExtent;
        }
    }

    vk::PresentModeKHR VulkanRHI::chooseSwapPresentMode(const std::vector<vk::PresentModeKHR> &modes) {

        // 不限制帧率:
        //   1. MAILBOX   : 不阻塞、不撕裂, present 立即返回, 帧率只受 GPU/CPU 限制
        //   2. IMMEDIATE : 完全不等待垂直同步, 可能撕裂
        //   3. FIFO      : 驱动不支持前两者时的兜底 (垂直同步)
        for (vk::PresentModeKHR mode : modes) {
            if (mode == vk::PresentModeKHR::eMailbox) {
                return mode;
            }
        }

        for (vk::PresentModeKHR mode : modes) {
            if (mode == vk::PresentModeKHR::eImmediate) {
                return mode;
            }
        }

        return vk::PresentModeKHR::eFifo;
    }

    bool VulkanRHI::createImageVMA(vk::ImageCreateInfo &info, VmaMemoryUsage memory_usage, vk::Image &image,
        VmaAllocation&allocation) {

        // 1. VMA allocation info
        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = memory_usage;

        VkImage vkImage = VK_NULL_HANDLE;

        // 2. 调用 VMA
        VkResult result = vmaCreateImage(
            m_assets_allocator,
            reinterpret_cast<VkImageCreateInfo*>(&info),
            &allocInfo,
            &vkImage,
            &allocation,
            nullptr
        );

        if (result != VK_SUCCESS) {
            LOG_INFO("Failed to create image");
            return false;
        }

        // 3. 转回 vulkan-hpp handle
        image = vk::Image(vkImage);
        LOG_INFO("Success to create image");

        return true;

    }


    vk::ImageView VulkanRHI::createImageView(vk::ImageViewCreateInfo &info) {
        return  m_device.createImageView(info);
    }


    bool VulkanRHI::createGraphicsPipeline(
        const vk::GraphicsPipelineCreateInfo& pipeline_create_info,
        vk::Pipeline&                         pipeline)
    {

        pipeline = m_device.createGraphicsPipeline(nullptr, pipeline_create_info).value;

        return true;
    }

    vk::DescriptorPool VulkanRHI::getDescriptorPool() {
        return m_descriptor_pool;
    }

    bool VulkanRHI::allocateDescriptorSets(
            const vk::DescriptorSetAllocateInfo& dst_set_allocate_info,
            vk::DescriptorSet&                   descriptor_set) {

        // pool 耗尽时 vulkan-hpp 会抛异常 (不会返回空 vector),
        // 必须捕获, 否则进程直接终止。
        try {
            std::vector<vk::DescriptorSet> descriptor_sets =
                m_device.allocateDescriptorSets(dst_set_allocate_info);

            if (descriptor_sets.empty()) {
                LOG_ERROR("allocateDescriptorSets failed: empty result");
                return false;
            }

            descriptor_set = descriptor_sets[0];
            return true;
        } catch (const vk::SystemError& err) {
            LOG_ERROR("allocateDescriptorSets failed: {}", err.what());
            descriptor_set = nullptr;
            return false;
        }
    }

    void VulkanRHI::freeDescriptorSets(std::vector<vk::DescriptorSet>& descriptor_sets) {
        if (descriptor_sets.empty() || !m_descriptor_pool || !m_device) {
            descriptor_sets.clear();
            return;
        }

        // 过滤空句柄, 避免 vkFreeDescriptorSets 收到 VK_NULL_HANDLE
        std::vector<vk::DescriptorSet> valid_sets;
        valid_sets.reserve(descriptor_sets.size());
        for (vk::DescriptorSet descriptor_set : descriptor_sets) {
            if (descriptor_set) {
                valid_sets.push_back(descriptor_set);
            }
        }

        if (!valid_sets.empty()) {
            try {
                (void)m_device.freeDescriptorSets(m_descriptor_pool, valid_sets);
            } catch (const vk::SystemError& err) {
                LOG_WARN("freeDescriptorSets failed: {}", err.what());
            }
        }

        descriptor_sets.clear();
    }

    void VulkanRHI::createBufferVMA(
        vk::DeviceSize       size,
        vk::BufferUsageFlags usage,
        VmaMemoryUsage       memoryUsage,
        vk::Buffer&          buffer,
        VmaAllocation&       allocation)
    {
        // 1. 填 buffer 描述
        vk::BufferCreateInfo bufferInfo{};
        bufferInfo.size        = size;
        bufferInfo.usage       = usage;
        bufferInfo.sharingMode = vk::SharingMode::eExclusive;

        // 2. 填分配策略
        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = memoryUsage;

        // 3. 调 VMA 创建
        VkBuffer           cBuffer = VK_NULL_HANDLE;
        VkBufferCreateInfo cBufferInfo = static_cast<VkBufferCreateInfo>(bufferInfo);

        if (vmaCreateBuffer(m_assets_allocator, &cBufferInfo, &allocInfo, &cBuffer, &allocation, nullptr) != VK_SUCCESS)
        {
            throw std::runtime_error("failed to create buffer with VMA!");
        }
        buffer = cBuffer;
    }

    void VulkanRHI::destroyBuffer(vk::Buffer& buffer, VmaAllocation& allocation) {
        if (buffer) {
            vmaDestroyBuffer(m_assets_allocator, buffer, allocation);
            buffer     = nullptr;
            allocation = nullptr;
        }
    }

    void VulkanRHI::destroyImage(vk::Image& image, VmaAllocation& allocation) {
        if (image) {
            vmaDestroyImage(m_assets_allocator, image, allocation);
            image      = nullptr;
            allocation = nullptr;
        }
    }

    void VulkanRHI::destroyImageView(vk::ImageView& image_view) {
        // image view 由 vk::Device 管理, 与 VMA 无关
        if (image_view && m_device) {
            m_device.destroyImageView(image_view);
            image_view = nullptr;
        }
    }

    void VulkanRHI::cmdMapMemory(VmaAllocation& allocation,void* pdata)
    {
        vmaMapMemory(m_assets_allocator, allocation, &pdata);
    }
    void VulkanRHI::cmdCopyMemory(VmaAllocation& allocation,void* pdata,size_t offset, size_t date_size)
    {
        vmaCopyMemoryToAllocation(m_assets_allocator,pdata,allocation,offset,date_size);
    }

    void VulkanRHI::cmdUnMapMemory(VmaAllocation& allocation)
    {
        vmaUnmapMemory(m_assets_allocator, allocation);
    }

    void VulkanRHI::updateDescriptorSets(const std::vector<vk::WriteDescriptorSet> write_dst_sets) {
        m_device.updateDescriptorSets(static_cast<uint32_t>(write_dst_sets.size()), write_dst_sets.data(), 0, nullptr);

    }


    vk::Sampler VulkanRHI::getOrCreateDefaultSampler(RHIDefaultSamplerType type) {
        if (type == Default_Sampler_Linear) {
            if (m_linear_sampler == nullptr) {
                m_linear_sampler = VulkanUtil::getOrCreateLinearSampler(m_physical_device, m_device);
            }
            return m_linear_sampler;
        }

        if (m_nearest_sampler == nullptr) {
            m_nearest_sampler = VulkanUtil::getOrCreateNearestSampler(m_physical_device, m_device);
        }
        return m_nearest_sampler;
    }

    void* VulkanRHI::mapBuffer(VmaAllocation allocation) {
        void* mapped_data = nullptr;
        vmaMapMemory(m_assets_allocator, allocation, &mapped_data);
        return mapped_data;
    }

    void VulkanRHI::unmapBuffer(VmaAllocation allocation) {
        vmaUnmapMemory(m_assets_allocator, allocation);
    }

    void VulkanRHI::flushBuffer(VmaAllocation allocation, vk::DeviceSize offset, vk::DeviceSize size) {
        // size 传 VK_WHOLE_SIZE 时由 VMA 负责对齐, 避免非一致性内存的 range 对齐问题
        vmaFlushAllocation(m_assets_allocator, allocation, offset, size);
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

    void VulkanRHI::waitIdle() {
        if (m_device) {
            (void)m_device.waitIdle();
        }
    }

    bool VulkanRHI::submitRendering() {
        m_current_command_buffer.end();

        // 每张 swapchain image 使用独立的 present 信号量
        if (m_current_swapchain_image_index >=
            m_image_finished_for_presentation_semaphores.size()) {
            LOG_ERROR("invalid swapchain image index for semaphore: {}",
                      m_current_swapchain_image_index);
            return false;
        }

        vk::Semaphore& render_finished_semaphore =
            m_image_finished_for_presentation_semaphores[m_current_swapchain_image_index];

        vk::PipelineStageFlags wait_stage = vk::PipelineStageFlagBits::eColorAttachmentOutput;

        vk::SubmitInfo submit_info{};
        submit_info.waitSemaphoreCount   = 1;
        submit_info.pWaitSemaphores      = &m_image_available_for_render_semaphores[m_current_frame_index];
        submit_info.pWaitDstStageMask    = &wait_stage;
        submit_info.commandBufferCount   = 1;
        submit_info.pCommandBuffers      = &m_current_command_buffer;
        submit_info.signalSemaphoreCount = 1;
        submit_info.pSignalSemaphores    = &render_finished_semaphore;

        (void)m_graphics_queue.submit(1, &submit_info, m_is_frame_in_flight_fences[m_current_frame_index]);

        vk::PresentInfoKHR present_info{};
        present_info.waitSemaphoreCount = 1;
        present_info.pWaitSemaphores    = &render_finished_semaphore;
        present_info.swapchainCount     = 1;
        present_info.pSwapchains        = &m_swapchain;
        present_info.pImageIndices      = &m_current_swapchain_image_index;

        // presentKHR 在 out-of-date / suboptimal 时会抛出异常而不是返回错误码
        bool ok = true;
        try {
            vk::Result present_result = m_present_queue.presentKHR(present_info);
            if (present_result == vk::Result::eSuboptimalKHR) {
                m_swapchain_out_of_date = true;
            } else if (present_result != vk::Result::eSuccess) {
                LOG_ERROR("present failed: {}", vk::to_string(present_result));
                ok = false;
            }
        } catch (const vk::OutOfDateKHRError&) {
            // 窗口尺寸变化后的正常路径: 标记并让上层重建
            m_swapchain_out_of_date = true;
            LOG_INFO("present: swapchain out of date, defer to recreate");
        } catch (const vk::SystemError& err) {
            LOG_ERROR("present failed: {}", err.what());
            ok = false;
        }

        m_current_frame_index = (m_current_frame_index + 1) % k_max_frames_in_flight;

        return ok;
    }

    void VulkanRHI::mapBufferMemory(VmaAllocation allocation, const void *data, size_t size) {

        void* mappedData = nullptr;
        vmaMapMemory(m_assets_allocator, allocation, &mappedData);
        memcpy(mappedData, data, size);
        // 非一致性内存必须 flush, 否则 GPU 可能读到旧数据
        vmaFlushAllocation(m_assets_allocator, allocation, 0, VK_WHOLE_SIZE);
        vmaUnmapMemory(m_assets_allocator, allocation);

    }


    vk::CommandBuffer VulkanRHI::getCurrentCommandBuffer() {

        return m_current_command_buffer;
    };

}

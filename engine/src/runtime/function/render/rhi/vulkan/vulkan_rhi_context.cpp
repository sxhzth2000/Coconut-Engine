//
// vulkan_rhi_context.cpp (Vulkan RHI implementation split by responsibility)
//

#include "vulkan_rhi.h"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <set>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/window_system.h"

namespace Coconut {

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

}  // namespace Coconut

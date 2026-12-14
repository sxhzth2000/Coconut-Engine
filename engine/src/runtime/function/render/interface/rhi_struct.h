//
// Created by TanHao on 2026/1/12.
//

#pragma once
#include <vulkan/vulkan.hpp>

struct SwapChainDesc {
    vk::Extent2D extent;
    vk::Format image_format;
    vk::Viewport viewport;
    vk::Rect2D scissor;
    std::vector<vk::ImageView> image_views;
};

struct DepthImageDesc {
    vk::Image depth_image =nullptr;
    vk::ImageView depth_image_view =nullptr;
    vk::Format depth_format;
};


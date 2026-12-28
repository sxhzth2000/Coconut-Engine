//
// UIPass: ImGui 后端初始化、停靠布局与每帧 UI 主入口
//

#include "runtime/function/render/pass/ui_pass.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_vulkan.h>

#include "runtime/core/base/file_dialog.h"
#include "runtime/core/base/macro.h"
#include "runtime/core/meta/reflection_imgui.h"
#include "runtime/editor/scene_serializer.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/physics/physics_system.h"
#include "runtime/function/render/resource/render_resource.h"
#include "runtime/function/render/rhi/vulkan/vulkan_rhi.h"
#include "runtime/function/render/scene/render_scene.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/resource/primitives/primitive_mesh.h"

namespace Coconut {

    UIPass::~UIPass() {
        // 兜底: 正常情况下由 RenderSystem::destroy() 显式调用 destroy()
        destroy();
    }


    void UIPass::destroy() {
        if (!m_rhi) {
            return;
        }

        LOG_INFO("UIPass::destroy start");

        // 1. ImGui backend 必须先关闭: 它的字体贴图/descriptor 依赖 device
        shutdownImGui();

        // 2. framebuffer (附件是 swapchain image view, 由 RHI 拥有, 不能在这里销毁)
        for (vk::Framebuffer& framebuffer : m_swap_chain_framebuffers) {
            m_rhi->destroyFramebuffer(framebuffer);
        }
        m_swap_chain_framebuffers.clear();

        // 3. render pass
        m_rhi->destroyRenderPass(m_framebuffer.render_pass);

        m_framebuffer.attachments.clear();
        m_framebuffer.width  = 0;
        m_framebuffer.height = 0;

        LOG_INFO("UIPass::destroy end");
    }


    void UIPass::recreateSwapchainResources() {
        if (!m_rhi) {
            return;
        }

        LOG_INFO("UIPass::recreateSwapchainResources start");

        // 1. 释放旧 framebuffer (附件是旧 swapchain image view)
        for (vk::Framebuffer& framebuffer : m_swap_chain_framebuffers) {
            m_rhi->destroyFramebuffer(framebuffer);
        }
        m_swap_chain_framebuffers.clear();

        // 2. 释放旧 render pass (attachment format 可能随 swapchain 变化)
        m_rhi->destroyRenderPass(m_framebuffer.render_pass);

        // 3. 重建
        setupRenderPass();
        setupFramebuffers();

        // 4. 同步 ImGui backend 的 image 数量 (它按 image 数量管理 per-frame 缓冲)
        if (m_imgui_initialized) {
            const uint32_t image_count =
                static_cast<uint32_t>(m_rhi->getSwapchainInfo().image_views.size());
            if (image_count >= 2) {
                ImGui_ImplVulkan_SetMinImageCount(image_count);
            }
        }

        LOG_INFO("UIPass::recreateSwapchainResources end");
    }


    void UIPass::init(const RenderPassInitInfo* info) {
        LOG_INFO("UIPass::init begin");

        RenderPass::init(info);

        if (!m_rhi) {
            LOG_ERROR("rhi is null!");
            return;
        }

        setupRenderPass();
        setupFramebuffers();
        initImGui();

        LOG_INFO("UIPass::init end");
    }


    void UIPass::setupRenderPass() {
        const auto& swapchain_info = m_rhi->getSwapchainInfo();

        m_framebuffer.width  = static_cast<int>(swapchain_info.extent.width);
        m_framebuffer.height = static_cast<int>(swapchain_info.extent.height);

        // UI pass 的附件就是 swapchain image:
        //   - loadOp = Load, 保留主渲染 pass 的结果
        //   - initialLayout = ColorAttachmentOptimal (与 MainCameraPass 的 finalLayout 一致)
        //   - finalLayout = PresentSrcKHR, 由这个 pass 负责最终呈现布局
        vk::AttachmentDescription color_attachment{};
        color_attachment.format         = swapchain_info.image_format;
        color_attachment.samples        = vk::SampleCountFlagBits::e1;
        color_attachment.loadOp         = vk::AttachmentLoadOp::eLoad;
        color_attachment.storeOp        = vk::AttachmentStoreOp::eStore;
        color_attachment.stencilLoadOp  = vk::AttachmentLoadOp::eDontCare;
        color_attachment.stencilStoreOp = vk::AttachmentStoreOp::eDontCare;
        color_attachment.initialLayout  = vk::ImageLayout::eColorAttachmentOptimal;
        color_attachment.finalLayout    = vk::ImageLayout::ePresentSrcKHR;

        vk::AttachmentReference color_reference{};
        color_reference.attachment = 0;
        color_reference.layout     = vk::ImageLayout::eColorAttachmentOptimal;

        vk::SubpassDescription subpass{};
        subpass.pipelineBindPoint    = vk::PipelineBindPoint::eGraphics;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments    = &color_reference;

        // 上一个 pass 写入 swapchain image、本 pass 以 Load 方式读取并混合,
        // 因此需要把颜色写入的可见性延伸到本 pass。
        vk::SubpassDependency dependencies[2] = {};

        dependencies[0].srcSubpass      = VK_SUBPASS_EXTERNAL;
        dependencies[0].dstSubpass      = 0;
        dependencies[0].srcStageMask    = vk::PipelineStageFlagBits::eColorAttachmentOutput;
        dependencies[0].srcAccessMask   = vk::AccessFlagBits::eColorAttachmentWrite;
        dependencies[0].dstStageMask    = vk::PipelineStageFlagBits::eColorAttachmentOutput;
        dependencies[0].dstAccessMask   = vk::AccessFlagBits::eColorAttachmentRead |
                                          vk::AccessFlagBits::eColorAttachmentWrite;
        dependencies[0].dependencyFlags = vk::DependencyFlagBits::eByRegion;

        dependencies[1].srcSubpass      = 0;
        dependencies[1].dstSubpass      = VK_SUBPASS_EXTERNAL;
        dependencies[1].srcStageMask    = vk::PipelineStageFlagBits::eColorAttachmentOutput;
        dependencies[1].srcAccessMask   = vk::AccessFlagBits::eColorAttachmentWrite;
        dependencies[1].dstStageMask    = vk::PipelineStageFlagBits::eBottomOfPipe;
        dependencies[1].dstAccessMask   = {};
        dependencies[1].dependencyFlags = vk::DependencyFlagBits::eByRegion;

        vk::RenderPassCreateInfo render_pass_info{};
        render_pass_info.attachmentCount = 1;
        render_pass_info.pAttachments    = &color_attachment;
        render_pass_info.subpassCount    = 1;
        render_pass_info.pSubpasses      = &subpass;
        render_pass_info.dependencyCount = 2;
        render_pass_info.pDependencies   = dependencies;

        if (!m_rhi->createRenderPass(render_pass_info, m_framebuffer.render_pass)) {
            LOG_ERROR("failed to create UI render pass");
        }
    }


    void UIPass::setupFramebuffers() {
        const auto& swapchain_info = m_rhi->getSwapchainInfo();

        m_swap_chain_framebuffers.resize(swapchain_info.image_views.size());

        for (size_t i = 0; i < swapchain_info.image_views.size(); ++i) {
            vk::ImageView attachment = swapchain_info.image_views[i];

            vk::FramebufferCreateInfo framebuffer_info{};
            framebuffer_info.renderPass      = m_framebuffer.render_pass;
            framebuffer_info.attachmentCount = 1;
            framebuffer_info.pAttachments    = &attachment;
            framebuffer_info.width           = swapchain_info.extent.width;
            framebuffer_info.height          = swapchain_info.extent.height;
            framebuffer_info.layers          = 1;

            if (!m_rhi->createFramebuffer(framebuffer_info, m_swap_chain_framebuffers[i])) {
                LOG_ERROR("failed to create UI framebuffer: {}", i);
            }
        }

        LOG_INFO("UI framebuffers created: {}", m_swap_chain_framebuffers.size());
    }


    void UIPass::initImGui() {
        auto* vulkan_rhi = dynamic_cast<VulkanRHI*>(m_rhi.get());
        if (!vulkan_rhi || !vulkan_rhi->m_device) {
            LOG_ERROR("UIPass requires VulkanRHI");
            return;
        }

        if (vulkan_rhi->m_window == nullptr) {
            LOG_ERROR("window is null");
            return;
        }

        if (ImGui::GetCurrentContext() != nullptr) {
            LOG_WARN("ImGui context already exists, UI pass will reuse it");
        } else {
            ImGui::CreateContext();
        }

        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        // docking 分支: 启用窗口停靠
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

        // 布局持久化: 保存窗口位置 / 停靠 (docking) 关系到 imgui.ini。
        // 下次启动自动恢复, 无需每次重排布局。
        // 不写 imgui_log.txt (日志走 spdlog)。
        io.IniFilename = "imgui.ini";
        io.LogFilename = nullptr;

        // 布局文件不存在时, 先给出一次性的默认布局 (见下方 DockBuilder 逻辑)。
        // 注意: 这里只判断文件是否存在, 真正的默认布局在第 313 行附近的 dockspace 初始化里。

        ImGui::StyleColorsDark();
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowRounding    = 6.0f;
        style.ChildRounding     = 4.0f;
        style.FrameRounding     = 4.0f;
        style.PopupRounding     = 4.0f;
        style.ScrollbarRounding = 4.0f;
        style.GrabRounding      = 4.0f;
        style.WindowBorderSize  = 1.0f;
        style.WindowPadding     = ImVec2(12.0f, 12.0f);

        ImVec4* colors = style.Colors;
        colors[ImGuiCol_WindowBg]           = ImVec4(0.055f, 0.065f, 0.085f, 0.94f);
        colors[ImGuiCol_TitleBg]            = ImVec4(0.080f, 0.100f, 0.120f, 1.00f);
        colors[ImGuiCol_TitleBgActive]      = ImVec4(0.100f, 0.220f, 0.190f, 1.00f);
        colors[ImGuiCol_CheckMark]          = ImVec4(0.350f, 0.900f, 0.700f, 1.00f);
        colors[ImGuiCol_SliderGrab]         = ImVec4(0.300f, 0.800f, 0.620f, 1.00f);
        colors[ImGuiCol_SliderGrabActive]   = ImVec4(0.400f, 0.950f, 0.750f, 1.00f);
        colors[ImGuiCol_Separator]          = ImVec4(1.000f, 1.000f, 1.000f, 0.12f);
        colors[ImGuiCol_SeparatorHovered]   = ImVec4(0.350f, 0.900f, 0.700f, 0.60f);
        colors[ImGuiCol_Button]             = ImVec4(0.140f, 0.260f, 0.240f, 1.00f);
        colors[ImGuiCol_ButtonHovered]      = ImVec4(0.200f, 0.400f, 0.340f, 1.00f);
        colors[ImGuiCol_ButtonActive]       = ImVec4(0.250f, 0.500f, 0.420f, 1.00f);

        if (!ImGui_ImplGlfw_InitForVulkan(vulkan_rhi->m_window, true)) {
            LOG_ERROR("failed to initialize ImGui GLFW backend");
            ImGui::DestroyContext();
            return;
        }

        ImGui_ImplVulkan_InitInfo init_info{};
        init_info.ApiVersion       = VK_API_VERSION_1_2;
        init_info.Instance         = static_cast<VkInstance>(vulkan_rhi->m_instance);
        init_info.PhysicalDevice   = static_cast<VkPhysicalDevice>(vulkan_rhi->m_physical_device);
        init_info.Device           = static_cast<VkDevice>(vulkan_rhi->m_device);
        init_info.QueueFamily      = vulkan_rhi->m_queue_indices.graphics_family.value();
        init_info.Queue            = static_cast<VkQueue>(vulkan_rhi->m_graphics_queue);
        // 由 ImGui 内部创建 descriptor pool (带 FREE_DESCRIPTOR_SET 标志)
        init_info.DescriptorPool     = VK_NULL_HANDLE;
        init_info.DescriptorPoolSize = 16;
        // v1.93+: RenderPass/Subpass/MSAASamples 移入 PipelineInfoMain
        init_info.PipelineInfoMain.RenderPass   = static_cast<VkRenderPass>(m_framebuffer.render_pass);
        init_info.PipelineInfoMain.Subpass      = 0;
        init_info.PipelineInfoMain.MSAASamples  = VK_SAMPLE_COUNT_1_BIT;
        // ImGui 的 per-frame 顶点/索引缓冲数量与 swapchain image 数量一致,
        // 避免 3 帧在飞时复用还在 GPU 上使用的缓冲。
        const uint32_t swapchain_image_count =
            static_cast<uint32_t>(m_rhi->getSwapchainInfo().image_views.size());
        init_info.MinImageCount = swapchain_image_count;
        init_info.ImageCount    = swapchain_image_count;
        init_info.CheckVkResultFn    = [](VkResult err) {
            if (err != VK_SUCCESS) {
                LOG_ERROR("ImGui Vulkan backend error: {}", static_cast<int>(err));
            }
        };

        if (!ImGui_ImplVulkan_Init(&init_info)) {
            LOG_ERROR("failed to initialize ImGui Vulkan backend");
            ImGui_ImplGlfw_Shutdown();
            ImGui::DestroyContext();
            return;
        }

        // v1.93+: 字体纹理由 ImGui_ImplVulkan_Init() 内部自动创建,
        // CreateFontsTexture() 已被移除。
        m_imgui_initialized = true;

        LOG_INFO("ImGui initialized (Vulkan backend, {} swapchain images)", init_info.ImageCount);
    }


    void UIPass::shutdownImGui() {
        if (!m_imgui_initialized) {
            return;
        }

        if (m_rhi) {
            auto* vulkan_rhi = dynamic_cast<VulkanRHI*>(m_rhi.get());
            if (vulkan_rhi && vulkan_rhi->m_device) {
                (void)vulkan_rhi->m_device.waitIdle();
            }
        }

        ImGui_ImplVulkan_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();

        m_imgui_initialized = false;
    }


    void UIPass::setupDefaultLayout() {        // 只在首次运行 (imgui.ini 不存在) 时建立默认布局。
        // 之后用户拖动 / 停靠的布局会保存到 imgui.ini, 下次自动恢复。
        ImGuiIO& io = ImGui::GetIO();
        const bool has_layout = std::filesystem::exists(io.IniFilename ? io.IniFilename : "");
        if (has_layout) {
            return;
        }

        ImGuiViewport* viewport = ImGui::GetMainViewport();
        // 与 DockSpaceOverViewport() 内部使用同一个 dockspace id,
        // 否则 DockBuilder 会作用到一个空节点上。
        ImGuiID dockspace_id = viewport->ID;

        ImGui::DockBuilderRemoveNode(dockspace_id);
        ImGui::DockBuilderAddNode(dockspace_id, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockspace_id, viewport->Size);

        // 左侧主面板 (统计 / 渲染设置), 右侧实体检查器
        ImGuiID dock_left  = dockspace_id;
        ImGuiID dock_right = ImGui::DockBuilderSplitNode(dock_left, ImGuiDir_Right, 0.42f,
                                                         nullptr, &dock_left);
        ImGuiID dock_bottom = ImGui::DockBuilderSplitNode(dock_left, ImGuiDir_Down, 0.30f,
                                                          nullptr, &dock_left);

        ImGui::DockBuilderDockWindow("Coconut Engine", dock_left);
        ImGui::DockBuilderDockWindow("Scene", dock_right);
        ImGui::DockBuilderDockWindow("Asset", dock_bottom);
        ImGui::DockBuilderFinish(dockspace_id);

        LOG_INFO("ImGui: default dock layout created (saved to imgui.ini on next frame)");
    }


    void UIPass::buildUI(const UIRenderStats& stats, UIRenderSettings& settings) {
        const ImVec4 accent(0.35f, 0.90f, 0.70f, 1.0f);

        // 处理拖放进窗口的文件 (每帧消费一次, 按扩展名分流)
        handleDroppedFiles();

        // docking 分支: 创建覆盖整个 viewport 的 dockspace,
        // 让下面的面板窗口可以停靠到屏幕边缘。
        // PassthruCentralNode 保持中央区域透明 (露出 3D 场景)。
        ImGui::DockSpaceOverViewport(0, nullptr, ImGuiDockNodeFlags_PassthruCentralNode);

        // 首次运行建立默认停靠布局; 之后由 imgui.ini 持久化恢复
        setupDefaultLayout();

        ImGui::SetNextWindowPos(ImVec2(16.0f, 16.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(400.0f, 0.0f), ImGuiCond_FirstUseEver);
        ImGui::Begin("Coconut Engine");

        // ---- 统计 (默认展开) ----
        if (ImGui::CollapsingHeader("Statistics", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Text("FPS: %.1f  (%.2f ms)", stats.fps, stats.frame_time_ms);
            ImGui::Text("Time: %.1f s", stats.total_time);
            ImGui::Text("Resolution: %u x %u", stats.width, stats.height);
            ImGui::Text("Draw calls: %u  (deferred %u / forward %u)", stats.draw_calls,
                        stats.draw_calls - stats.transparent_draw_calls,
                        stats.transparent_draw_calls);
            ImGui::Text("Vertices: %u   Triangles: %u", stats.vertex_count, stats.triangle_count);
            ImGui::Text("ECS entities: %u", stats.entity_count);
        }

        // ---- Render Settings ----
        if (ImGui::CollapsingHeader("Render Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderFloat("Sun intensity", &settings.light_intensity, 0.0f, 10.0f, "%.2f");
            ImGui::DragFloat3("Sun direction", &settings.sun_direction.x, 0.01f, -1.0f, 1.0f, "%.2f");
            ImGui::SliderFloat("Ambient intensity", &settings.ambient_intensity, 0.0f, 1.0f, "%.2f");

            // ---- 环境贴图 (IBL) ----
            ImGui::SeparatorText("Environment Map (IBL)");
            ImGui::SetNextItemWidth(-180.0f);
            ImGui::InputText("##env_path", m_env_map_path, IM_ARRAYSIZE(m_env_map_path));
            ImGui::SameLine();
            if (ImGui::Button("...##env")) {
                const std::string picked =
                    openFileDialog("打开环境贴图", FileFilters::Image(), "exr");
                if (!picked.empty()) {
                    std::snprintf(m_env_map_path, sizeof(m_env_map_path), "%s",
                                  toProjectRelative(picked).c_str());
                }
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("浏览 HDR / EXR 环境贴图");
            }
            ImGui::SameLine();
            if (ImGui::Button("Load Env")) {
                if (m_render_resource) {
                    if (m_render_resource->loadEnvironmentMap(m_env_map_path)) {
                        m_scene_status = std::string("Loaded env map: ") + m_env_map_path;
                    } else {
                        m_scene_status = std::string("Failed to load env map: ") + m_env_map_path;
                    }
                }
            }

            // 环境光强度 (直接作用于 shader 的 frame.light_color.w)
            float env_intensity = m_render_resource
                                      ? m_render_resource->environmentIntensity()
                                      : 1.0f;
            if (ImGui::SliderFloat("Env intensity", &env_intensity, 0.0f, 4.0f, "%.2f")) {
                if (m_render_resource) {
                    m_render_resource->setEnvironmentIntensity(env_intensity);
                }
            }

            const bool has_env = m_render_resource && m_render_resource->hasEnvironmentMap();
            ImGui::TextDisabled("  %s", has_env ? "environment map loaded (IBL active)"
                                                : "no environment map (constant ambient)");
        }

        // ---- Transparent Material ----
        if (ImGui::CollapsingHeader("Transparent Material")) {
            // 目标等效不透明度: 0 = 完全透明, 1 = 完全不透明
            ImGui::SliderFloat("Glass opacity", &settings.glass_opacity, 0.0f, 1.0f, "%.3f");
            ImGui::TextDisabled("  transmission %.1f%%   (0 = invisible, 1 = solid)",
                                (1.0f - settings.glass_opacity) * 100.0f);
            if (ImGui::Button("Reset glass opacity")) {
                settings.glass_opacity = 0.11f;
            }
        }

        // ---- Physics ----
        if (ImGui::CollapsingHeader("Physics (Jolt)", ImGuiTreeNodeFlags_DefaultOpen)) {
            buildPhysicsSection();
        }

        // ---- Time ----
        if (ImGui::CollapsingHeader("Time")) {
            ImGui::SliderFloat("Frame rate limit", &settings.target_frame_rate, 0.0f, 240.0f, "%.0f");
            ImGui::TextDisabled("  0 = unlimited");
        }

        // ---- Panels ----
        if (ImGui::CollapsingHeader("Panels", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Show scene inspector", &settings.show_scene_inspector);
            ImGui::Checkbox("Show assets", &settings.show_asset_panel);
            ImGui::Checkbox("ImGui demo", &settings.show_imgui_demo);
        }

        ImGui::TextDisabled("G-Buffer: normal | albedo | ARM + D32 depth");

        ImGui::End();

        if (settings.show_scene_inspector) {
            buildSceneInspector();
        }

        if (settings.show_asset_panel) {
            buildAssetPanel();
        }

        if (settings.show_imgui_demo) {
            ImGui::ShowDemoWindow(&settings.show_imgui_demo);
        }
    }


    void UIPass::beginFrame() {
        if (!m_imgui_initialized) {
            return;
        }

        ImGui_ImplGlfw_NewFrame();
        ImGui_ImplVulkan_NewFrame();
        ImGui::NewFrame();

        // 注意: 不在这里 buildUI()。UI 内容在 draw() 中构建,
        // 但 NewFrame 必须提前, 这样 InputSystem::update() 读到的
        // WantCaptureKeyboard/Mouse 才是当前帧的正确值。
    }


    void UIPass::draw(uint32_t current_swapchain_image_index, const UIRenderStats& stats,
                      UIRenderSettings& settings) {
        if (current_swapchain_image_index >= m_swap_chain_framebuffers.size()) {
            LOG_ERROR("invalid swapchain image index: {}", current_swapchain_image_index);
            return;
        }

        ImDrawData* draw_data = nullptr;

        if (m_imgui_initialized) {
            // NewFrame 已在 beginFrame() 中完成, 这里只构建 UI 并渲染
            buildUI(stats, settings);

            ImGui::Render();
            draw_data = ImGui::GetDrawData();
        }

        vk::CommandBuffer command_buffer = m_rhi->getCurrentCommandBuffer();
        const auto&       swapchain_info = m_rhi->getSwapchainInfo();

        // 即使 ImGui 没有初始化, 也要执行这个 render pass:
        // 需要把 swapchain image 从 ColorAttachmentOptimal 转到 PresentSrcKHR。
        vk::RenderPassBeginInfo render_pass_begin_info{};
        render_pass_begin_info.renderPass  = m_framebuffer.render_pass;
        render_pass_begin_info.framebuffer = m_swap_chain_framebuffers[current_swapchain_image_index];
        render_pass_begin_info.renderArea  = vk::Rect2D(vk::Offset2D(0, 0), swapchain_info.extent);
        render_pass_begin_info.clearValueCount = 0;
        render_pass_begin_info.pClearValues    = nullptr;

        m_rhi->cmdBeginRenderPass(command_buffer, render_pass_begin_info);

        const vk::Viewport viewport(0.0f, 0.0f, static_cast<float>(swapchain_info.extent.width),
                                    static_cast<float>(swapchain_info.extent.height), 0.0f, 1.0f);
        const vk::Rect2D   scissor(vk::Offset2D(0, 0), swapchain_info.extent);
        m_rhi->cmdSetViewport(command_buffer, viewport);
        m_rhi->cmdSetScissor(command_buffer, scissor);

        if (m_imgui_initialized && draw_data != nullptr && draw_data->CmdListsCount > 0) {
            ImGui_ImplVulkan_RenderDrawData(draw_data, static_cast<VkCommandBuffer>(command_buffer));
        }

        command_buffer.endRenderPass();
    }



}  // namespace Coconut

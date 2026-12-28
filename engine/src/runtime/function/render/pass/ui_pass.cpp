//
// UI pass (ImGui overlay)
//

#include "ui_pass.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <vector>

#include <imgui.h>
// DockBuilder API (首次布局用), 属于 ImGui 内部头
#include <imgui_internal.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_vulkan.h>

#include "runtime/core/base/macro.h"
#include "runtime/core/base/file_dialog.h"
#include "runtime/core/meta/reflection_imgui.h"
#include "runtime/function/physics/physics_system.h"
#include "runtime/function/render/render_scene.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/interface/vulkan/vulkan_rhi.h"
#include "runtime/function/render/render_resource.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/resource/primitives/primitive_mesh.h"
#include "runtime/editor/scene_serializer.h"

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

    std::string UIPass::toProjectRelative(const std::string& absolute_path) const {
        namespace fs = std::filesystem;

        if (absolute_path.empty()) {
            return absolute_path;
        }

        fs::path p(absolute_path);
        if (!p.is_absolute()) {
            return absolute_path;
        }

        std::error_code ec;
        const fs::path cwd = fs::current_path(ec);

        // 优先转成相对当前工作目录 (构建目录), 场景/资源都用相对路径
        const fs::path rel_cwd = fs::relative(p, cwd, ec);
        if (!ec && !rel_cwd.empty() && rel_cwd.string().rfind("..", 0) != 0) {
            return rel_cwd.generic_string();
        }

        // 回退: 相对 "engine/assert" 的祖先目录, 即向上找 assert 的位置
        for (fs::path dir = cwd; !dir.empty(); dir = dir.parent_path()) {
            const fs::path assert_dir = dir / "assert";
            if (fs::exists(assert_dir, ec)) {
                const fs::path rel = fs::relative(p, dir, ec);
                if (!ec && rel.string().rfind("..", 0) != 0) {
                    return rel.generic_string();
                }
                break;
            }
            if (!dir.has_parent_path()) {
                break;
            }
        }

        // 无法相对化: 原样返回绝对路径 (也能用, 只是不便携带)
        return p.generic_string();
    }

    std::string UIPass::toLowerExtension(const std::string& path) const {
        const size_t dot = path.find_last_of('.');
        if (dot == std::string::npos) {
            return std::string{};
        }
        std::string ext = path.substr(dot);
        for (char& c : ext) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return ext;
    }

    void UIPass::handleDroppedFiles() {
        if (!m_render_scene || !m_render_resource) {
            return;
        }

        auto window_system = g_runtime_global_context.m_window_system;
        if (!window_system) {
            return;
        }

        const std::vector<std::string> dropped = window_system->consumeDroppedFiles();
        for (const std::string& raw : dropped) {
            if (raw.empty()) {
                continue;
            }

            const std::string path = toProjectRelative(raw);
            const std::string ext  = toLowerExtension(path);

            // ---- 按扩展名分流 ----
            if (ext == ".gltf" || ext == ".glb") {
                // 模型: 加载并追加到场景
                loadModel(path);
                LOG_INFO("drop: loaded model '{}'", path);
            } else if (ext == ".exr" || ext == ".hdr") {
                // HDR 环境贴图
                if (m_render_resource->loadEnvironmentMap(path)) {
                    std::snprintf(m_env_map_path, sizeof(m_env_map_path), "%s", path.c_str());
                    m_scene_status = "Env map: " + path;
                }
                LOG_INFO("drop: env map '{}'", path);
            } else if (ext == ".cscene") {
                // 场景: 覆盖路径并加载。
                // 注意: buildUI 开头调用本函数, 此时尚未开始遍历实体, clear registry 安全。
                std::snprintf(m_scene_path, sizeof(m_scene_path), "%s", path.c_str());
                std::string error;
                SceneEnvironmentSettings env;
                if (SceneSerializer::load(path, *m_render_scene, &error, &env)) {
                    m_render_resource->requestGeometryRebuild();
                    m_render_scene->ensureSceneEntities();

                    // 恢复环境贴图 (贴图槽已并入 rebuildGeometryFromRecipes 末尾)
                    if (env.enabled && !env.environment_map_path.empty()) {
                        m_render_resource->loadEnvironmentMap(env.environment_map_path);
                        m_render_resource->setEnvironmentIntensity(env.environment_intensity);
                        std::snprintf(m_env_map_path, sizeof(m_env_map_path), "%s",
                                      env.environment_map_path.c_str());
                    }

                    m_selected_entity = entt::null;
                    m_scene_status = "Loaded (drop): " + path;
                } else {
                    m_scene_status = "Load failed (drop): " + error;
                }
                LOG_INFO("drop: scene '{}' loaded={}", path, error.empty());
            } else if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" ||
                       ext == ".tga" || ext == ".bmp") {
                // 图片: 若当前选中实体有 StaticMesh, 换到它的第一个 submesh Base Color 槽
                if (m_selected_entity != entt::null) {
                    auto& registry = m_render_scene->registry();
                    if (auto* sm = registry.try_get<StaticMeshComponent>(m_selected_entity)) {
                        if (!sm->submeshes.empty()) {
                            SubMesh& sub = sm->submeshes[0];
                            sub.material.base_color_texture = path;

                            if (sub.material.material_index >= 0 &&
                                m_render_resource->setMaterialTexture(sub.material.material_index,
                                                                      0, path)) {
                                m_scene_status = "Base color -> " + path;
                            } else {
                                m_scene_status = "换纹理失败: " + path;
                            }
                        } else {
                            m_scene_status = "拖放图片: 选中实体没有子网格";
                        }
                    } else {
                        m_scene_status = "拖放图片: 选中实体没有 StaticMesh";
                    }
                } else {
                    m_scene_status = "拖放图片: 请先在场景中选中一个实体";
                }
                LOG_INFO("drop: image '{}'", path);
            } else {
                m_scene_status = "不支持的文件类型: " + path;
                LOG_WARN("drop: unsupported file '{}'", path);
            }
        }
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

    // -------------------------------------------------------------------------
    // 资源系统面板
    //
    // 展示 ResourceManager 的加载状态: 每个资源的耗时、引用计数、状态,
    // 并提供强制重载与热重载检查。
    // -------------------------------------------------------------------------
    void UIPass::buildAssetPanel() {
        auto asset_manager = g_runtime_global_context.m_resource_manager;
        if (!asset_manager) {
            return;
        }

        ImGui::SetNextWindowPos(ImVec2(432.0f, 552.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(560.0f, 280.0f), ImGuiCond_FirstUseEver);

        if (!ImGui::Begin("Assets")) {
            ImGui::End();
            return;
        }

        ImGui::Text("Total loads: %u", asset_manager->totalLoads());
        ImGui::Separator();

        const auto records = asset_manager->getAllRecords();

        if (records.empty()) {
            ImGui::TextDisabled("No assets loaded yet.");
            ImGui::End();
            return;
        }

        if (ImGui::BeginTable("assets", 4,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Asset");
            ImGui::TableSetupColumn("State");
            ImGui::TableSetupColumn("Time");
            ImGui::TableSetupColumn("Refs");
            ImGui::TableHeadersRow();

            for (const AssetRecord* record : records) {
                if (!record) {
                    continue;
                }

                ImGui::TableNextRow();

                // 资源名
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(record->source_path.c_str());

                // 状态
                ImGui::TableSetColumnIndex(1);
                switch (record->state) {
                    case AssetLoadState::Ready:
                        ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.5f, 1.0f), "Ready");
                        break;
                    case AssetLoadState::Loading:
                        ImGui::TextColored(ImVec4(0.9f, 0.8f, 0.3f, 1.0f), "Loading");
                        break;
                    case AssetLoadState::Failed:
                        ImGui::TextColored(ImVec4(0.9f, 0.35f, 0.35f, 1.0f), "Failed");
                        break;
                    default:
                        ImGui::TextDisabled("NotLoaded");
                        break;
                }

                // 耗时
                ImGui::TableSetColumnIndex(2);
                ImGui::Text("%.2f ms", record->load_time_ms);

                // 引用计数
                ImGui::TableSetColumnIndex(3);
                ImGui::Text("%u", record->ref_count);
            }

            ImGui::EndTable();
        }

        // 失败原因
        for (const AssetRecord* record : records) {
            if (record && record->state == AssetLoadState::Failed && !record->error.empty()) {
                ImGui::TextColored(ImVec4(0.9f, 0.35f, 0.35f, 1.0f), "%s: %s",
                                   record->source_path.c_str(), record->error.c_str());
            }
        }

        ImGui::Separator();

        // 操作按钮
        if (ImGui::Button("Check hot reload")) {
            const auto reloaded = asset_manager->checkHotReload();
            if (reloaded.empty()) {
                LOG_INFO("ResourceManager: no source file changed");
            }
        }

        ImGui::SameLine();
        ImGui::TextDisabled("(source .gltf changed -> reimport + reload)");

        ImGui::End();
    }

    // -------------------------------------------------------------------------
    // ECS 组件检视器
    //
    // 左侧实体列表 (支持名称过滤 + 只看透明材质), 右侧显示选中实体的
    // Transform / Mesh / Material / PBRMaterial / Visibility 组件属性。
    // -------------------------------------------------------------------------
    void UIPass::buildSceneInspector() {
        if (!m_render_scene) {
            return;
        }

        ImGui::SetNextWindowPos(ImVec2(432.0f, 16.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(560.0f, 520.0f), ImGuiCond_FirstUseEver);

        if (!ImGui::Begin("Scene Inspector (ECS)")) {
            ImGui::End();
            return;
        }

        auto& registry = m_render_scene->registry();

        // ---------------- 场景存取栏 ----------------
        buildSceneToolbar();

        ImGui::Separator();

        // 没有选中实体时, 默认选中第一个带骨骼的实体, 打开后即可看到骨骼/动画面板
        if (m_selected_entity == entt::null || !registry.valid(m_selected_entity)) {
            m_selected_entity = entt::null;
            auto skeleton_view = registry.view<SkeletonComponent>();
            for (auto [entity, skeleton] : skeleton_view.each()) {
                (void)skeleton;
                m_selected_entity = entity;
                break;
            }
        }

        // ---------------- 实体列表 ----------------
        ImGui::Text("Entities: %zu", registry.view<StaticMeshComponent>().size());
        ImGui::SameLine();
        ImGui::Checkbox("Transparent only", &m_filter_transparent_only);

        // 添加 / 复制 / 删除
        buildAddEntityMenu();

        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##filter", "filter by name...", m_entity_filter,
                                 IM_ARRAYSIZE(m_entity_filter));

        const std::string filter_lower = [&] {
            std::string s(m_entity_filter);
            std::transform(s.begin(), s.end(), s.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return s;
        }();

        ImGui::BeginChild("entity_list", ImVec2(200.0f, 0.0f), true);

        // 显示所有具名实体 (含相机/灯光等场景级实体)
        auto view = registry.view<NameComponent>();
        for (auto [entity, name] : view.each()) {
            // 透明过滤 (只对有网格的实体有意义)
            if (m_filter_transparent_only &&
                (!registry.all_of<TransparentTag>(entity) ||
                 !registry.all_of<StaticMeshComponent>(entity))) {
                continue;
            }

            // 名称过滤
            if (!filter_lower.empty()) {
                std::string name_lower = name.name;
                std::transform(name_lower.begin(), name_lower.end(), name_lower.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (name_lower.find(filter_lower) == std::string::npos) {
                    continue;
                }
            }

            const bool is_transparent = registry.all_of<TransparentTag>(entity);
            const bool selected = (m_selected_entity == entity);

            if (is_transparent) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.85f, 1.0f, 1.0f));
            }

            char label[160];
            std::snprintf(label, sizeof(label), "%s%s", name.name.c_str(),
                          is_transparent ? "  [T]" : "");

            if (ImGui::Selectable(label, selected)) {
                // 切换选中实体时, 结束上一个实体可能残留的"路径编辑中"状态并触发重载
                if (m_selected_entity != entt::null && m_selected_entity != entity) {
                    if (auto* prev = registry.try_get<LuaScriptComponent>(m_selected_entity)) {
                        if (prev->editing_path) {
                            prev->editing_path     = false;
                            prev->reload_requested = true;
                        }
                    }
                }
                m_selected_entity = entity;
            }

            if (is_transparent) {
                ImGui::PopStyleColor();
            }
        }

        ImGui::EndChild();

        // ---------------- 组件属性 ----------------
        ImGui::SameLine();
        ImGui::BeginChild("components", ImVec2(0.0f, 0.0f), true);

        if (m_selected_entity != entt::null && registry.valid(m_selected_entity)) {
            buildEntityComponents(m_selected_entity);
        } else {
            ImGui::TextDisabled("Select an entity to inspect its components.");
        }

        ImGui::EndChild();

        ImGui::End();
    }

    // -------------------------------------------------------------------------
    // 场景存取栏
    // -------------------------------------------------------------------------
    void UIPass::buildSceneToolbar() {
        if (!m_render_scene) {
            return;
        }

        ImGui::SeparatorText("Scene");

        ImGui::SetNextItemWidth(-230.0f);
        ImGui::InputText("##scene_path", m_scene_path, IM_ARRAYSIZE(m_scene_path));
        ImGui::SameLine();
        if (ImGui::Button("...##scene")) {
            const std::string picked = openFileDialog("打开场景", FileFilters::Scene(), "cscene");
            if (!picked.empty()) {
                std::snprintf(m_scene_path, sizeof(m_scene_path), "%s",
                              toProjectRelative(picked).c_str());
            }
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("浏览场景文件 (.cscene)");
        }

        ImGui::SameLine();
        if (ImGui::Button("Save")) {
            // 几何来源已记录在每个实体的 StaticMeshComponent 配方里,
            // 环境贴图设置也一起存盘。
            SceneEnvironmentSettings env;
            if (m_render_resource) {
                env.environment_map_path = m_render_resource->environmentMapPath();
                env.environment_intensity = m_render_resource->environmentIntensity();
                env.enabled = m_render_resource->hasEnvironmentMap();
            }
            if (SceneSerializer::save(*m_render_scene, m_scene_path, &env)) {
                m_scene_status = std::string("Saved: ") + m_scene_path;
            } else {
                m_scene_status = std::string("Save failed: ") + m_scene_path;
            }
        }

        ImGui::SameLine();
        if (ImGui::Button("Load")) {
            std::string error;
            SceneEnvironmentSettings env;

            // 1. 恢复所有实体/组件 (内部会 clear registry, 再按 JSON 重建)。
            //    包括每个几何实体的"来源配方" (StaticMeshComponent)。
            if (!SceneSerializer::load(m_scene_path, *m_render_scene, &error, &env)) {
                m_scene_status = std::string("Load failed: ") + error;
            } else {
                // 2. 只恢复 CPU 组件; GPU 几何重建不能在这里做 (命令已录制,
                //    此时销毁旧 buffer 会触发 VUID)。改为请求下一帧重建。
                m_render_resource->requestGeometryRebuild();

                // 3. 确保场景始终有相机/灯光 (旧场景文件或删过相机时兜底)。
                //    注意: load 末尾已恢复句柄, 这里只补缺失的。
                m_render_scene->ensureSceneEntities();

                // 4. 恢复环境贴图 (IBL)。
                //    贴图槽的重新加载已合并进 rebuildGeometryFromRecipes() 末尾,
                //    (几何重建在下一帧 tick 执行, 那时材质表已就绪)。
                if (m_render_resource) {
                    if (env.enabled && !env.environment_map_path.empty()) {
                        m_render_resource->loadEnvironmentMap(env.environment_map_path);
                        m_render_resource->setEnvironmentIntensity(env.environment_intensity);
                        std::snprintf(m_env_map_path, sizeof(m_env_map_path), "%s",
                                      env.environment_map_path.c_str());
                    }
                }

                m_selected_entity = entt::null;
                m_scene_status    = std::string("Loaded: ") + m_scene_path;
            }
        }

        // ---- 动态加载外部模型 ----
        ImGui::SeparatorText("Load Model (glTF / glb)");
        ImGui::SetNextItemWidth(-190.0f);
        ImGui::InputText("##model_path", m_model_path, IM_ARRAYSIZE(m_model_path));
        ImGui::SameLine();
        if (ImGui::Button("...##model")) {
            const std::string picked = openFileDialog("打开模型", FileFilters::Model(), "gltf");
            if (!picked.empty()) {
                std::snprintf(m_model_path, sizeof(m_model_path), "%s",
                              toProjectRelative(picked).c_str());
            }
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("浏览模型文件 (.gltf / .glb)");
        }
        ImGui::SameLine();
        if (ImGui::Button("Load Model")) {
            loadModel(m_model_path);
        }
        ImGui::TextDisabled("  支持拖放模型/图片/场景/EXR 到窗口, 或点 ... 浏览");

        if (!m_scene_status.empty()) {
            ImGui::TextDisabled("%s", m_scene_status.c_str());
        }
    }

    // -------------------------------------------------------------------------
    // 添加实体菜单
    //
    // 从场景已有的网格/材质中挑选, 新实体共享同一份顶点/索引缓冲,
    // 只增加一个 draw call, 不占额外显存。
    // -------------------------------------------------------------------------
    void UIPass::buildAddEntityMenu() {
        if (!m_render_scene) {
            return;
        }

        auto& registry = m_render_scene->registry();

        ImGui::SameLine();

        if (ImGui::Button("Add")) {
            ImGui::OpenPopup("add_entity_menu");
        }

        if (ImGui::BeginPopup("add_entity_menu")) {
            // ---- 场景实体 (相机 / 灯光) ----
            ImGui::TextDisabled("Scene entities:");

            if (m_render_scene->cameraEntity() == entt::null) {
                if (ImGui::Selectable("Camera")) {
                    m_render_scene->ensureSceneEntities();
                    m_scene_status = "Added camera";
                }
            } else {
                ImGui::TextDisabled("Camera (exists)");
            }

            if (m_render_scene->directionalLightEntity() == entt::null) {
                if (ImGui::Selectable("Directional light")) {
                    m_render_scene->ensureSceneEntities();
                    m_scene_status = "Added directional light";
                }
            } else {
                ImGui::TextDisabled("Directional light (exists)");
            }

            if (m_render_scene->pointLightEntity() == entt::null) {
                if (ImGui::Selectable("Point light")) {
                    m_render_scene->ensureSceneEntities();
                    m_scene_status = "Added point light";
                }
            } else {
                ImGui::TextDisabled("Point light (exists)");
            }

            if (m_render_scene->ambientLightEntity() == entt::null) {
                if (ImGui::Selectable("Ambient light")) {
                    m_render_scene->ensureSceneEntities();
                    m_scene_status = "Added ambient light";
                }
            } else {
                ImGui::TextDisabled("Ambient light (exists)");
            }

            ImGui::Separator();

            // ---- 内置图元 ----
            ImGui::TextDisabled("Add primitive:");

            struct PrimitiveEntry {
                GeometryType type;
                const char*  label;
            };

            const PrimitiveEntry primitives[] = {
                {GeometryType::Box, "Cube"},
                {GeometryType::Sphere, "Sphere"},
                {GeometryType::Plane, "Plane"},
                {GeometryType::Cylinder, "Cylinder"},
                {GeometryType::Capsule, "Capsule"},
            };

            for (const PrimitiveEntry& entry : primitives) {
                if (ImGui::Selectable(entry.label)) {
                    addPrimitiveEntity(entry.type);
                }
            }

            ImGui::Separator();

            // ---- 带骨骼的人物模型 (GPU 蒙皮演示) ----
            ImGui::TextDisabled("Skinned character:");
            if (ImGui::Selectable("Monster (骨骼怪兽, 17 段动画)")) {
                loadModel("assert/characters/Monster/Monster.glb");
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("加载 Quaternius Creep 怪兽 (55 关节, 17 段动画, GPU 蒙皮);\n"
                                  "选中后可在 Inspector 的 SkeletonComponent 中切换动画或修改关节局部 TRS");
            }

            ImGui::Separator();

            // ---- Lua 脚本演示 ----
            ImGui::TextDisabled("Scripting:");
            if (ImGui::Selectable("Lua Script Object (Cube + spin.lua)")) {
                const entt::entity previous = m_selected_entity;
                addPrimitiveEntity(GeometryType::Box);
                if (m_selected_entity != previous && m_selected_entity != entt::null &&
                    registry.valid(m_selected_entity)) {
                    LuaScriptComponent lua;
                    lua.script_path = "assert/scripts/spin.lua";
                    registry.emplace_or_replace<LuaScriptComponent>(m_selected_entity, lua);
                    if (auto* transform =
                            registry.try_get<TransformComponent>(m_selected_entity)) {
                        transform->position = glm::vec3(1.05f, -1.35f, 1.45f);
                    }
                    m_scene_status = "Added Lua script object (spin.lua)";
                }
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("添加一个立方体并挂上 LuaScriptComponent;\n"
                                  "assert/scripts/spin.lua 每帧绕 Y 轴旋转它");
            }

            ImGui::Separator();

            // ---- 复制已有网格 ----
            ImGui::TextDisabled("Duplicate an existing mesh:");

            auto view = registry.view<NameComponent, StaticMeshComponent>();
            int  index = 0;

            for (auto [entity, name, sm] : view.each()) {
                (void)sm;

                ImGui::PushID(index++);
                if (ImGui::Selectable(name.name.c_str())) {
                    const entt::entity created = m_render_scene->duplicateEntity(entity);
                    if (created != entt::null) {
                        m_selected_entity = created;
                        m_scene_status    = "Duplicated: " + name.name;
                    }
                }
                ImGui::PopID();
            }

            ImGui::Separator();

            if (ImGui::Selectable("Empty entity")) {
                const entt::entity created = m_render_scene->createEntity("NewEntity");
                m_selected_entity = created;
                m_scene_status    = "Created empty entity";
            }

            // 反射测试实体: 挂上 ReflectionTestComponent,
            // 用于直观验证 ImGui 控件是反射自动生成的
            if (ImGui::Selectable("Reflection Test (反射测试)")) {
                const entt::entity created = m_render_scene->createEntity("ReflectionTest");
                m_render_scene->registry().emplace<ReflectionTestComponent>(created);
                m_selected_entity = created;
                m_scene_status    = "Created reflection test entity";
            }

            ImGui::EndPopup();
        }

        // 删除 / 复制当前选中
        const bool has_selection =
            m_selected_entity != entt::null && registry.valid(m_selected_entity);

        ImGui::SameLine();
        ImGui::BeginDisabled(!has_selection);
        if (ImGui::Button("Duplicate")) {
            const entt::entity created = m_render_scene->duplicateEntity(m_selected_entity);
            if (created != entt::null) {
                m_selected_entity = created;
                m_scene_status    = "Duplicated selection";
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Remove")) {
            m_render_scene->removeEntity(m_selected_entity);
            m_selected_entity = entt::null;
            m_scene_status    = "Removed entity";
        }
        ImGui::EndDisabled();
    }

    // -------------------------------------------------------------------------
    // 添加内置图元实体
    //
    // 流程: 生成网格 -> 追加到 GPU 缓冲 -> 创建材质 -> 创建实体
    // -------------------------------------------------------------------------
    void UIPass::loadModel(const std::string& path) {
        if (!m_render_scene || !m_render_resource) {
            m_scene_status = "Cannot load model: resource not bound";
            return;
        }

        auto asset_manager = g_runtime_global_context.m_resource_manager;
        if (!asset_manager) {
            m_scene_status = "Cannot load model: AssetManager unavailable";
            return;
        }

        // 1. 通过 AssetManager 直接解析 glTF/GLB 源文件
        std::string error;
        auto scene_data = asset_manager->loadSync(path, &error);
        if (!scene_data) {
            m_scene_status = "Load model failed: " + error;
            LOG_ERROR("UIPass::loadModel: {}", error);
            return;
        }

        // 2. 追加顶点/索引到 GPU, 每个 submesh 创建材质
        if (scene_data->meshes.empty()) {
            m_scene_status = "Load model failed: scene has no meshes";
            LOG_ERROR("UIPass::loadModel: scene has no meshes: {}", path);
            return;
        }

        std::vector<RenderResource::AppendedSubMesh> submeshes;
        if (!m_render_resource->appendScene(*scene_data, submeshes)) {
            m_scene_status = "Load model failed: cannot append to GPU";
            return;
        }

        // 3. 一个 StaticMesh = 一个实体, 所有 submesh 内嵌其中 (每个含独立材质)
        const std::string model_name = std::filesystem::path(path).stem().string();
        const entt::entity entity = m_render_scene->createEntity(model_name);
        auto& registry = m_render_scene->registry();

        StaticMeshComponent static_mesh;
        static_mesh.source      = GeometrySource::Model;
        static_mesh.source_path = path;

        for (const auto& sub : submeshes) {
            SubMesh entry;
            entry.index_start     = sub.index_start;
            entry.index_count     = sub.index_count;
            // glTF 节点的世界变换: 顶点是节点局部坐标, 少了这一句车轮/指针
            // 会全部堆到模型原点 (每个 submesh 只能共用实体的那一个矩阵)。
            entry.local_transform = sub.local_transform;
            entry.skin_index       = sub.skin_index;
            entry.material.material_index      = sub.material_index;
            entry.material.base_color_factor   = sub.base_color;
            entry.material.metallic_factor     = 0.0f;
            entry.material.roughness_factor    = 0.55f;
            // 透明属性必须从 glTF 材质复制过来: syncMaterials() 每帧用组件值
            // 覆盖 GPU uniform, 少了这几行 alpha_mode 会被打回 0 (OPAQUE),
            // 玻璃就在 G-Buffer 里被画成不透明面片。
            entry.material.alpha_mode        = sub.alpha_mode;
            entry.material.double_sided      = sub.double_sided;
            entry.material.has_alpha_texture = sub.has_alpha_texture;
            // 贴图槽路径留空 = 沿用 glTF 原始贴图 (appendScene 已按材质索引绑定好 view)。
            // 不能用 "gltf" 占位: applyTextureSlotsFromComponents 会把非空路径当文件
            // 去 loadTextureToPool("gltf")，导致 "can't fopen" 报错。
            entry.material.base_color_texture         = "";
            entry.material.metallic_roughness_texture = "";
            entry.material.normal_texture             = "";
            entry.material.occlusion_texture          = "";
            entry.material.emissive_texture           = "";
            static_mesh.submeshes.push_back(std::move(entry));
        }

        // 有 BLEND 子网格 -> 打上透明标记 (UI 过滤 / 存档用)。
        const bool any_transparent =
            std::any_of(submeshes.begin(), submeshes.end(),
                        [](const RenderResource::AppendedSubMesh& s) { return s.alpha_mode == 2; });
        if (any_transparent) {
            registry.emplace_or_replace<TransparentTag>(entity);
        }

        registry.emplace<StaticMeshComponent>(entity, std::move(static_mesh));

        // 蒙皮网格: 从 glTF skin 构建骨骼组件 (关节层级 / 绑定姿态 / 逆绑定矩阵)。
        // 之后每帧由 RenderPipeline 按 local TRS 重算蒙皮矩阵并在 GPU 顶点着色器完成蒙皮。
        int32_t skin_index = -1;
        for (const auto& sub : submeshes) {
            if (sub.skin_index >= 0) {
                skin_index = sub.skin_index;
                break;
            }
        }
        bool        has_skeleton = false;
        std::string skeleton_info;
        if (skin_index >= 0) {
            SkeletonComponent skeleton;
            if (buildSkeletonFromScene(*scene_data, skin_index, skeleton)) {
                LOG_INFO("UIPass::loadModel: skeleton '{}' built ({} joints, {} animations) from '{}'",
                         skeleton.name, skeleton.joints.size(), skeleton.animations.size(), path);
                skeleton_info = " + skeleton '" + skeleton.name + "' (" +
                                std::to_string(skeleton.joints.size()) + " joints)";
                if (!skeleton.animations.empty()) {
                    skeleton_info += ", " + std::to_string(skeleton.animations.size()) +
                                     " animations";
                    const bool has_default =
                        skeleton.current_animation >= 0 &&
                        skeleton.current_animation <
                            static_cast<int32_t>(skeleton.animations.size());
                    if (has_default) {
                        skeleton_info += ", playing '" +
                                         skeleton.animations[static_cast<size_t>(
                                             skeleton.current_animation)].name + "'";
                    }
                }
                has_skeleton = true;
                registry.emplace<SkeletonComponent>(entity, std::move(skeleton));
            } else {
                LOG_WARN("UIPass::loadModel: skin {} found but failed to build skeleton '{}'",
                         skin_index, path);
            }
        }

        const int created = static_cast<int>(submeshes.size());

        if (created > 0) {
            // 选中新加载的实体, 方便直接在 Inspector 中查看/编辑 (例如骨骼面板)
            m_selected_entity = entity;
        }
        m_scene_status = "Loaded model: " + std::to_string(created) + " submeshes from " + path +
                         (has_skeleton ? skeleton_info : std::string{});
        LOG_INFO("UIPass::loadModel: {} submeshes loaded from {}", created, path);
    }

    void UIPass::addPrimitiveEntity(GeometryType type, const RigidBodyComponent* rigid_body) {
        if (!m_render_scene || !m_render_resource) {
            m_scene_status = "Cannot add primitive: resource not bound";
            return;
        }

        // 1. 按类型准备几何与默认颜色
        Geometry    geometry;
        glm::vec4   base_color(0.8f, 0.8f, 0.82f, 1.0f);
        std::string name;

        switch (type) {
            case GeometryType::Box:
                geometry   = Geometry::makeBox(glm::vec3(0.5f));
                base_color = glm::vec4(0.85f, 0.55f, 0.35f, 1.0f);  // 橙
                name       = "Cube";
                break;

            case GeometryType::Sphere:
                geometry   = Geometry::makeSphere(0.5f);
                base_color = glm::vec4(0.45f, 0.70f, 0.90f, 1.0f);  // 蓝
                name       = "Sphere";
                break;

            case GeometryType::Plane:
                geometry   = Geometry::makePlane(1.0f);
                // 平面默认铺地板贴图 (见下方 sub.material), 基础色因子用白色避免染色
                base_color = glm::vec4(1.0f);
                name       = "Plane";
                break;

            case GeometryType::Cylinder:
                geometry   = Geometry::makeCylinder(0.4f, 0.5f);
                base_color = glm::vec4(0.75f, 0.75f, 0.45f, 1.0f);  // 黄
                name       = "Cylinder";
                break;

            case GeometryType::Capsule:
                geometry   = Geometry::makeCapsule(0.3f, 0.5f);
                base_color = glm::vec4(0.70f, 0.50f, 0.80f, 1.0f);  // 紫
                name       = "Capsule";
                break;
        }

        // 2. 追加到 GPU
        uint32_t index_start    = 0;
        uint32_t index_count    = 0;
        int32_t  material_index = -1;

        if (!m_render_resource->appendPrimitive(geometry, base_color, index_start, index_count,
                                                material_index)) {
            m_scene_status = "Failed to append primitive";
            LOG_ERROR("UIPass::addPrimitiveEntity: appendPrimitive failed");
            return;
        }

        // 3. 创建实体
        const entt::entity entity = m_render_scene->createEntity(name);

        // 3b. StaticMesh: 几何配方 + 单个 submesh (内嵌材质)
        StaticMeshComponent recipe;
        recipe.source                  = GeometrySource::Primitive;
        recipe.primitive_type          = static_cast<uint32_t>(type);
        recipe.primitive_half_extents  = geometry.half_extents;
        recipe.primitive_radius        = geometry.radius;
        recipe.primitive_half_height   = geometry.half_height;
        recipe.base_color              = base_color;

        SubMesh sub;
        sub.index_start    = index_start;
        sub.index_count    = index_count;
        sub.local_transform = glm::mat4(1.0f);
        sub.material.material_index    = material_index;
        sub.material.base_color_factor = base_color;
        sub.material.metallic_factor   = 0.0f;
        sub.material.roughness_factor  = 0.55f;

        // 平面默认关联内置地板贴图 (漫反射 + 粗糙度), 不再是纯色白模。
        // UV 由 RenderResource::syncMaterials() 自动切到世界空间平铺, 实体放大/旋转后
        // 贴图按 2m 一格自动重复, 纹素密度不变。
        if (type == GeometryType::Plane) {
            sub.material.base_color_texture         = "assert/textures/interior_tiles_diff_1k.jpg";
            sub.material.metallic_roughness_texture = "assert/textures/interior_tiles_rough_1k.exr";
            sub.material.base_color_factor          = base_color;
            sub.material.metallic_factor            = 0.0f;
            sub.material.roughness_factor           = 1.0f;
        }

        recipe.submeshes.push_back(std::move(sub));

        // 新材质创建时绑定的是默认白模贴图; appendPrimitive 不会触发
        // applyTextureSlotsFromComponents(), 这里立刻加载并绑上地板贴图,
        // 否则要等下一次场景重建才显示。
        if (type == GeometryType::Plane && material_index >= 0) {
            const auto& mat = recipe.submeshes[0].material;
            m_render_resource->setMaterialTexture(material_index, 0, mat.base_color_texture);
            m_render_resource->setMaterialTexture(material_index, 1,
                                                  mat.metallic_roughness_texture);
        }

        m_render_scene->registry().emplace<StaticMeshComponent>(entity, std::move(recipe));

        // 平面默认贴地, 其它图元稍微抬高避免与地面穿插
        if (auto* transform = m_render_scene->registry().try_get<TransformComponent>(entity)) {
            transform->use_source_matrix = false;
            transform->position = (type == GeometryType::Plane)
                                      ? glm::vec3(0.0f, -0.5f, 0.0f)
                                      : glm::vec3(0.0f, 0.5f, 0.0f);
        }

        // 可选: 同时挂上刚体组件 (由 PhysicsSystem 在下一次 update 创建 Jolt 刚体)
        if (rigid_body != nullptr) {
            m_render_scene->registry().emplace<RigidBodyComponent>(entity, *rigid_body);
        }

        m_selected_entity = entity;
        m_scene_status    = "Added " + name;
    }

    // -------------------------------------------------------------------------
    // 物理控制面板 (嵌入主窗口)
    // -------------------------------------------------------------------------
    void UIPass::buildPhysicsSection() {
        auto render_system = g_runtime_global_context.m_render_system;
        std::shared_ptr<PhysicsSystem> physics =
            render_system ? render_system->physicsSystem() : nullptr;

        if (!physics || !physics->isInitialized()) {
            ImGui::TextDisabled("Physics system unavailable");
            return;
        }

        bool enabled = physics->isEnabled();
        if (ImGui::Checkbox("Simulation enabled", &enabled)) {
            physics->setEnabled(enabled);
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(enabled);
        if (ImGui::Button("Step once")) {
            physics->requestSingleStep();
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("暂停状态下推进一个固定步长 (1/60 s)");
        }

        glm::vec3 gravity = physics->gravity();
        if (ImGui::DragFloat3("Gravity", &gravity.x, 0.05f, -50.0f, 50.0f, "%.2f")) {
            physics->setGravity(gravity);
        }

        ImGui::Text("Rigid bodies: %u", physics->bodyCount());

        if (ImGui::Button("Add falling cube")) {
            addPhysicsEntity(GeometryType::Box, true, glm::vec3(-0.45f, 1.1f, -0.45f));
        }
        ImGui::SameLine();
        if (ImGui::Button("Add falling sphere")) {
            addPhysicsEntity(GeometryType::Sphere, true, glm::vec3(0.45f, 1.3f, -0.45f));
        }
        ImGui::SameLine();
        if (ImGui::Button("Add ground")) {
            addPhysicsEntity(GeometryType::Plane, false, glm::vec3(0.0f, -0.5f, 0.0f));
        }
        ImGui::TextDisabled("  Inspector: select a mesh entity -> Add RigidBody");
    }

    // -------------------------------------------------------------------------
    // 添加一个带刚体的演示图元
    // -------------------------------------------------------------------------
    void UIPass::addPhysicsEntity(GeometryType type, bool dynamic, const glm::vec3& position) {
        if (!m_render_scene) {
            return;
        }

        RigidBodyComponent body;
        body.motion_type = dynamic ? RigidBodyMotionType::Dynamic
                                   : RigidBodyMotionType::Static;

        switch (type) {
            case GeometryType::Box:
                body.shape_type   = RigidBodyShapeType::Box;
                body.half_extents = glm::vec3(0.5f);
                body.mass         = 1.0f;
                break;
            case GeometryType::Sphere:
                body.shape_type = RigidBodyShapeType::Sphere;
                body.radius     = 0.5f;
                body.mass       = 1.0f;
                break;
            case GeometryType::Capsule:
                body.shape_type  = RigidBodyShapeType::Capsule;
                body.radius      = 0.3f;
                body.half_height = 0.7f;
                body.mass        = 1.0f;
                break;
            case GeometryType::Cylinder:
                body.shape_type  = RigidBodyShapeType::Cylinder;
                body.radius      = 0.4f;
                body.half_height = 0.5f;
                body.mass        = 1.0f;
                break;
            case GeometryType::Plane:
                // 平面网格是 2x2 的零厚度面片, 物理上用薄盒代替 (静态)。
                // 薄盒顶面要贴合平面网格 (位于实体本地 y=0), 所以碰撞体中心下移半高。
                body.shape_type      = RigidBodyShapeType::Box;
                body.half_extents    = glm::vec3(1.0f, 0.05f, 1.0f);
                body.collider_offset = glm::vec3(0.0f, -0.05f, 0.0f);
                body.friction        = 0.6f;
                body.restitution     = 0.0f;
                break;
        }

        addPrimitiveEntity(type, &body);

        // 覆盖默认生成位置 (用于错开多个演示物体)
        if (m_selected_entity != entt::null) {
            if (auto* transform =
                    m_render_scene->registry().try_get<TransformComponent>(m_selected_entity)) {
                transform->use_source_matrix = false;
                transform->position          = position;
            }
        }
    }

    // -------------------------------------------------------------------------
    // 根据 StaticMesh 配方推断并挂上 RigidBodyComponent
    // -------------------------------------------------------------------------
    void UIPass::attachRigidBodyComponent(entt::entity entity) {
        if (!m_render_scene) {
            return;
        }

        auto& registry = m_render_scene->registry();
        if (registry.all_of<RigidBodyComponent>(entity)) {
            return;
        }

        RigidBodyComponent body;  // 默认: Dynamic + Box 0.5

        const auto* static_mesh = registry.try_get<StaticMeshComponent>(entity);
        if (static_mesh != nullptr && static_mesh->source == GeometrySource::Primitive) {
            const auto type = static_cast<GeometryType>(static_mesh->primitive_type);
            switch (type) {
                case GeometryType::Box:
                    body.shape_type   = RigidBodyShapeType::Box;
                    body.half_extents = static_mesh->primitive_half_extents;
                    break;
                case GeometryType::Sphere:
                    body.shape_type = RigidBodyShapeType::Sphere;
                    body.radius     = static_mesh->primitive_radius;
                    break;
                case GeometryType::Capsule:
                    body.shape_type  = RigidBodyShapeType::Capsule;
                    body.radius      = static_mesh->primitive_radius;
                    body.half_height = static_mesh->primitive_half_height;
                    break;
                case GeometryType::Cylinder:
                    body.shape_type  = RigidBodyShapeType::Cylinder;
                    body.radius      = static_mesh->primitive_radius;
                    body.half_height = static_mesh->primitive_half_height;
                    break;
                case GeometryType::Plane:
                    body.motion_type  = RigidBodyMotionType::Static;
                    body.shape_type   = RigidBodyShapeType::Box;
                    body.half_extents = glm::vec3(static_mesh->primitive_half_extents.x, 0.05f,
                                                  static_mesh->primitive_half_extents.x);
                    // 薄盒顶面贴合平面网格 (网格本地 y=0): 碰撞体中心下移半高
                    body.collider_offset = glm::vec3(0.0f, -0.05f, 0.0f);
                    body.friction     = 0.6f;
                    body.restitution  = 0.0f;
                    break;
            }
        } else if (static_mesh != nullptr && static_mesh->source == GeometrySource::Model) {
            // 导入模型 (glTF/glb): 默认的 Box(0.5) 是以实体原点为中心的 1m 立方体,
            // 而模型原点常在底面/尺寸也小得多 -> 视觉网格悬空在碰撞体内部, 永远落不到地。
            // 这里用 CPU 镜像顶点 × submesh.local_transform 算实体本地 AABB,
            // 让 Box 尺寸匹配包围盒, 并用 collider_offset 把碰撞体中心移到包围盒中心。
            glm::vec3 bounds_min(0.0f), bounds_max(0.0f);
            const SkeletonComponent* skeleton = registry.try_get<SkeletonComponent>(entity);
            if (m_render_resource != nullptr &&
                m_render_resource->computeLocalBounds(*static_mesh, bounds_min, bounds_max,
                                                       skeleton)) {
                const glm::vec3 size = bounds_max - bounds_min;
                body.shape_type      = RigidBodyShapeType::Box;
                body.half_extents    = glm::max(size * 0.5f, glm::vec3(1.0e-3f));
                body.collider_offset = (bounds_min + bounds_max) * 0.5f;
                LOG_INFO("attachRigidBodyComponent: fitted Box half=({:.4f}, {:.4f}, {:.4f}) "
                         "offset=({:.4f}, {:.4f}, {:.4f})",
                         body.half_extents.x, body.half_extents.y, body.half_extents.z,
                         body.collider_offset.x, body.collider_offset.y, body.collider_offset.z);
            } else {
                LOG_WARN("attachRigidBodyComponent: cannot compute model bounds, "
                         "keeping default 1m box");
            }
        }

        registry.emplace<RigidBodyComponent>(entity, body);
        m_scene_status = "Added RigidBodyComponent";
    }

    void UIPass::buildEntityComponents(entt::entity entity) {
        if (!m_render_scene) {
            return;
        }

        auto& registry = m_render_scene->registry();

        // 每个实体的折叠状态独立
        ImGui::PushID(static_cast<int>(static_cast<uint32_t>(entity)));

        // ---- 反射驱动: 自动遍历所有已注册组件的字段 ----
        // 组件类型已在 precompile.json 登记并由 meta_parser 生成反射代码。
        // 添加新组件字段时, 只要重新生成, ImGui 会自动显示, 无需改这里。
        drawReflectiveComponent(registry, entity, "NameComponent", true);
        drawReflectiveComponent(registry, entity, "TransformComponent", true);
        drawReflectiveComponent(registry, entity, "CameraComponent", true);
        drawReflectiveComponent(registry, entity, "LightComponent", true);
        drawReflectiveComponent(registry, entity, "AmbientLightComponent", false);
        // StaticMeshComponent 面板内嵌所有 submesh (每个含材质编辑)
        drawReflectiveComponent(registry, entity, "StaticMeshComponent", false);

        // 骨骼组件 (手写面板: 关节树 + 局部 TRS 编辑)
        if (registry.all_of<SkeletonComponent>(entity)) {
            buildSkeletonPanel(entity);
        }

        // Lua 脚本组件 (手写面板: 路径 / 状态 / 热重载)
        if (registry.all_of<LuaScriptComponent>(entity)) {
            buildLuaScriptPanel(entity);
        } else {
            if (ImGui::Button("Add Lua Script")) {
                registry.emplace<LuaScriptComponent>(entity);
                m_scene_status = "Added LuaScriptComponent (assert/scripts/spin.lua)";
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("挂上 LuaScriptComponent, 由 LuaSystem 每帧执行 on_update(self, dt)");
            }
        }

        // 刚体组件: 反射驱动编辑 + 挂载/移除按钮
        drawReflectiveComponent(registry, entity, "RigidBodyComponent", true);
        if (registry.all_of<StaticMeshComponent>(entity)) {
            if (registry.all_of<RigidBodyComponent>(entity)) {
                if (ImGui::Button("Remove RigidBody")) {
                    registry.remove<RigidBodyComponent>(entity);
                    m_scene_status = "Removed RigidBodyComponent";
                }
            } else {
                if (ImGui::Button("Add RigidBody")) {
                    attachRigidBodyComponent(entity);
                }
            }
        }

        drawReflectiveComponent(registry, entity, "VisibilityComponent", true);
        // 反射 UI 可视化验证: 此组件的字段完全由反射驱动显示, 无手写控件
        drawReflectiveComponent(registry, entity, "ReflectionTestComponent", true);

        ImGui::TextDisabled("entity id: %u", static_cast<uint32_t>(entity));
        ImGui::PopID();
    }

    void UIPass::buildSkeletonPanel(entt::entity entity) {
        if (!m_render_scene) {
            return;
        }

        auto& registry = m_render_scene->registry();
        SkeletonComponent* skeleton = registry.try_get<SkeletonComponent>(entity);
        if (!skeleton) {
            return;
        }

        if (!ImGui::CollapsingHeader("SkeletonComponent (GPU Skinning)",
                                     ImGuiTreeNodeFlags_DefaultOpen)) {
            return;
        }

        ImGui::Text("name: %s | skin: %d | joints: %zu | animations: %zu",
                    skeleton->name.c_str(), skeleton->skin_index, skeleton->joints.size(),
                    skeleton->animations.size());
        ImGui::TextDisabled("Edit joint local T/R/S (rotation in degrees); changes apply live.");

        // ---- 动画播放 ----
        if (!skeleton->animations.empty()) {
            ImGui::SeparatorText("Animation");
            const int  clip_count = static_cast<int>(skeleton->animations.size());
            const bool has_clip =
                skeleton->current_animation >= 0 && skeleton->current_animation < clip_count;
            const char* preview =
                has_clip
                    ? skeleton->animations[static_cast<size_t>(skeleton->current_animation)]
                          .name.c_str()
                    : "(none)";
            ImGui::SetNextItemWidth(280.0f);
            if (ImGui::BeginCombo("Clip", preview)) {
                for (int i = 0; i < clip_count; ++i) {
                    const SkeletonAnimationClip& clip =
                        skeleton->animations[static_cast<size_t>(i)];
                    char label[192];
                    std::snprintf(label, sizeof(label), "%s  (%.2fs)", clip.name.c_str(),
                                  clip.duration);
                    ImGui::PushID(i);
                    const bool selected = (skeleton->current_animation == i);
                    if (ImGui::Selectable(label, selected)) {
                        playSkeletonAnimation(*skeleton, i, skeleton->loop);
                        m_scene_status = "Playing animation: " + clip.name;
                    }
                    if (selected) {
                        ImGui::SetItemDefaultFocus();
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }

            if (ImGui::Button(skeleton->playing ? "Pause" : "Play")) {
                if (!has_clip) {
                    playSkeletonAnimation(*skeleton, 0, skeleton->loop);
                } else {
                    skeleton->playing = !skeleton->playing;
                    if (skeleton->playing) {
                        applySkeletonAnimationAt(*skeleton, skeleton->current_time);
                    }
                }
            }
            ImGui::SameLine();
            ImGui::Checkbox("Loop", &skeleton->loop);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(120.0f);
            ImGui::DragFloat("Speed", &skeleton->playback_speed, 0.05f, 0.05f, 4.0f, "%.2fx");

            if (has_clip) {
                const SkeletonAnimationClip& clip =
                    skeleton->animations[static_cast<size_t>(skeleton->current_animation)];
                float time = skeleton->current_time;
                ImGui::SetNextItemWidth(280.0f);
                if (ImGui::SliderFloat("Time", &time, 0.0f,
                                       clip.duration > 0.0f ? clip.duration : 1.0f, "%.2fs")) {
                    skeleton->current_time = time;
                    applySkeletonAnimationAt(*skeleton, time);
                }
                ImGui::TextDisabled("clip %d/%d | %.2f / %.2f s | %s",
                                    skeleton->current_animation + 1, clip_count,
                                    skeleton->current_time, clip.duration,
                                    skeleton->playing ? "playing" : "paused");
            }
            ImGui::TextDisabled("Editing a joint's local TRS pauses playback.");
            ImGui::Separator();
        }

        if (ImGui::Button("Reset to bind pose")) {
            resetSkeletonToBindPose(*skeleton);
            m_scene_status = "Skeleton reset to bind pose";
        }
        ImGui::Separator();

        const int joint_count = static_cast<int>(skeleton->joints.size());
        std::vector<std::vector<int>> children(static_cast<size_t>(joint_count));
        std::vector<int> roots;
        for (int i = 0; i < joint_count; ++i) {
            const int parent = skeleton->joints[static_cast<size_t>(i)].parent;
            if (parent >= 0 && parent < joint_count && parent != i) {
                children[static_cast<size_t>(parent)].push_back(i);
            } else {
                roots.push_back(i);
            }
        }

        std::function<void(int)> draw_joint = [&](int index) {
            SkeletonPoseJoint& joint = skeleton->joints[static_cast<size_t>(index)];
            ImGui::PushID(index);

            // 名字的临时副本: 关节名来自组件, 避免后续修改 realloc 导致引用失效
            const bool default_open = (joint_count <= 24) || joint.parent < 0;
            ImGuiTreeNodeFlags node_flags = ImGuiTreeNodeFlags_OpenOnArrow;
            if (default_open) {
                node_flags |= ImGuiTreeNodeFlags_DefaultOpen;
            }
            const bool open = ImGui::TreeNodeEx(joint.name.c_str(), node_flags);
            if (open) {
                ImGui::TextDisabled("joint %d  parent %d  bind: T(%.3f, %.3f, %.3f) R(%.1f, %.1f, %.1f)",
                                    index, joint.parent,
                                    joint.bind_translation.x, joint.bind_translation.y,
                                    joint.bind_translation.z,
                                    joint.bind_rotation_degrees.x, joint.bind_rotation_degrees.y,
                                    joint.bind_rotation_degrees.z);

                bool changed = false;
                ImGui::SetNextItemWidth(240.0f);
                changed |= ImGui::DragFloat3("local translation", &joint.local_translation.x,
                                             0.005f, -100.0f, 100.0f, "%.3f");
                ImGui::SetNextItemWidth(240.0f);
                changed |= ImGui::DragFloat3("local rotation (deg)",
                                             &joint.local_rotation_degrees.x, 0.5f, -360.0f, 360.0f,
                                             "%.1f");
                ImGui::SetNextItemWidth(240.0f);
                changed |= ImGui::DragFloat3("local scale", &joint.local_scale.x, 0.01f, 0.01f,
                                             10.0f, "%.3f");

                if (ImGui::SmallButton("Reset joint to bind")) {
                    joint.local_translation      = joint.bind_translation;
                    joint.local_rotation_degrees = joint.bind_rotation_degrees;
                    joint.local_scale            = joint.bind_scale;
                    changed = true;
                }

                if (changed) {
                    // 手动改关节局部姿态时暂停动画, 否则下一帧会被动画采样覆盖
                    skeleton->playing = false;
                    // 立即重算, 面板里显示的蒙皮矩阵当帧即可更新
                    // (渲染管线每帧也会统一重算一次)
                    updateSkeletonPose(*skeleton);
                }

                if (ImGui::TreeNode("Matrices")) {
                    auto print_matrix = [](const glm::mat4& m) {
                        for (int r = 0; r < 4; ++r) {
                            ImGui::Text("% .4f % .4f % .4f % .4f",
                                        m[0][r], m[1][r], m[2][r], m[3][r]);
                        }
                    };
                    ImGui::TextUnformatted("world_matrix:");
                    print_matrix(joint.world_matrix);
                    ImGui::TextUnformatted("skin_matrix = world * inverse_bind:");
                    print_matrix(joint.skin_matrix);
                    ImGui::TreePop();
                }

                for (int child : children[static_cast<size_t>(index)]) {
                    draw_joint(child);
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        };

        for (int root : roots) {
            draw_joint(root);
        }
    }

    namespace {
        // "Create sample script" 写入的模板 (与 engine/assert/scripts/spin.lua 一致)
        const char* k_sample_lua_script = R"LUA(-- spin.lua: rotate this entity around the Y axis.
-- Lifecycle callbacks (all optional):
--   on_start(self)           called once after the script is loaded (or reloaded)
--   on_update(self, dt)      called every frame, dt in seconds
--   on_destroy(self)         called when the component/entity is removed

local speed = 1.6  -- radians per second

function on_start(self)
    log("spin.lua: start on '" .. self:get_name() .. "'")
end

function on_update(self, dt)
    local rx, ry, rz = self:get_rotation()
    self:set_rotation(rx, ry + speed * dt, rz)
end
)LUA";

        // 脚本路径是否存在 (与 LuaSystem 相同的查找顺序: 当前目录 -> engine/<path>)
        bool luaScriptFileExists(const std::string& path) {
            if (path.empty()) {
                return false;
            }
            std::error_code        ec;
            const std::filesystem::path p(path);
            if (p.is_absolute()) {
                return std::filesystem::is_regular_file(p, ec);
            }
            return std::filesystem::is_regular_file(p, ec) ||
                   std::filesystem::is_regular_file(std::filesystem::path("engine") / p, ec);
        }

    }  // namespace

    void UIPass::buildLuaScriptPanel(entt::entity entity) {
        if (!m_render_scene) {
            return;
        }

        auto& registry = m_render_scene->registry();
        LuaScriptComponent* comp = registry.try_get<LuaScriptComponent>(entity);
        if (!comp) {
            return;
        }

        if (!ImGui::CollapsingHeader("LuaScriptComponent",
                                     ImGuiTreeNodeFlags_DefaultOpen)) {
            // 折叠时面板不再提交 InputText: 清理编辑状态, 避免脚本一直停在"编辑路径中"
            if (comp->editing_path) {
                comp->editing_path     = false;
                comp->reload_requested = true;
            }
            return;
        }

        // ---- 脚本路径 ----
        char path_buf[256];
        std::snprintf(path_buf, sizeof(path_buf), "%s", comp->script_path.c_str());

        ImGui::SetNextItemWidth(-240.0f);
        if (ImGui::InputText("Script path", path_buf, sizeof(path_buf))) {
            comp->script_path = path_buf;
        }
        // 编辑中不让 LuaSystem 按中间路径反复重载; 结束编辑后再载入最终路径
        comp->editing_path = ImGui::IsItemActive();
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            comp->reload_requested = true;
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Lua 脚本路径 (相对工程根/可执行目录);\n"
                              "回车或失去焦点后重新加载脚本");
        }
        ImGui::SameLine();
        if (ImGui::Button("...##lua")) {
            const std::string picked =
                openFileDialog("打开 Lua 脚本", FileFilters::Lua(), "lua");
            if (!picked.empty()) {
                comp->script_path     = toProjectRelative(picked);
                comp->reload_requested = true;
                comp->editing_path     = false;
            }
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("浏览 Lua 脚本文件 (.lua)");
        }

        // ---- 开关 / 重载 ----
        ImGui::Checkbox("Enabled", &comp->enabled);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("取消勾选会调用 on_destroy 并停止执行; 重新勾选会再次执行 on_start");
        }
        ImGui::SameLine();
        ImGui::Checkbox("Auto reload", &comp->auto_reload);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("脚本文件保存后自动重新加载 (热重载)");
        }
        ImGui::SameLine();
        if (ImGui::Button("Reload")) {
            comp->reload_requested = true;
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("立即重新加载脚本 (重新调用 on_start)");
        }

        // ---- 文件不存在: 提示并提供创建示例脚本 ----
        if (!luaScriptFileExists(comp->script_path)) {
            ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.30f, 1.0f),
                               "Script file not found: %s", comp->script_path.c_str());
            if (ImGui::Button("Create sample script")) {
                std::error_code           ec;
                const std::filesystem::path target(comp->script_path);
                if (target.has_parent_path()) {
                    std::filesystem::create_directories(target.parent_path(), ec);
                }
                std::ofstream out(target, std::ios::binary | std::ios::trunc);
                if (out.is_open()) {
                    out << k_sample_lua_script;
                    out.close();
                    comp->reload_requested = true;
                    comp->editing_path     = false;
                    m_scene_status = "Created sample script: " + comp->script_path;
                } else {
                    m_scene_status = "Failed to create script: " + comp->script_path;
                }
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("在路径处写入一个绕 Y 轴旋转的示例脚本 (spin 演示)");
            }
        }

        // ---- 运行状态 / 错误信息 ----
        if (comp->running) {
            ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.55f, 1.0f), "Status: running");
        } else if (!comp->enabled) {
            ImGui::TextDisabled("Status: disabled");
        } else if (!comp->last_error.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.40f, 1.0f), "Status: error (stopped)");
        } else {
            ImGui::TextDisabled("Status: waiting to load");
        }

        if (!comp->last_error.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.45f, 0.40f, 1.0f));
            ImGui::TextWrapped("Error: %s", comp->last_error.c_str());
            ImGui::PopStyleColor();
        }

        // ---- API 提示 ----
        ImGui::SeparatorText("Script API");
        ImGui::TextDisabled("Callbacks: on_start / on_update / on_destroy");
        ImGui::TextDisabled("on_update(self, dt)  -- dt in seconds");
        ImGui::TextDisabled("self:get_name(), get_world_position(), is_valid()");
        ImGui::TextDisabled("self:get_position() / set_position(x, y, z)");
        ImGui::TextDisabled("self:get_rotation() / set_rotation(x, y, z) [rad]");
        ImGui::TextDisabled("self:get_rotation_degrees() / set_rotation_degrees()");
        ImGui::TextDisabled("self:get_scale() / set_scale(x, y, z)");
        ImGui::TextDisabled("log(...) / print(...), find_entity(name)");

        if (ImGui::Button("Remove Lua Script")) {
            registry.remove<LuaScriptComponent>(entity);
            m_scene_status = "Removed LuaScriptComponent";
            return;
        }
    }

    void UIPass::buildSubMeshList(entt::entity entity) {
        auto& registry = m_render_scene->registry();

        auto* sm = registry.try_get<StaticMeshComponent>(entity);
        if (!sm || sm->submeshes.empty()) {
            return;
        }

        const size_t count = sm->submeshes.size();
        char header[128];
        std::snprintf(header, sizeof(header), "SubMeshes (%zu mesh%s)", count,
                      count == 1 ? "" : "es");

        if (!ImGui::CollapsingHeader(header)) {
            return;
        }

        ImGui::TextDisabled("  %zu submesh(es), each with its own transform + material", count);

        for (size_t i = 0; i < count; ++i) {
            SubMesh& sub = sm->submeshes[i];

            ImGui::PushID(static_cast<int>(i));
            ImGui::Separator();

            char title[64];
            std::snprintf(title, sizeof(title), "SubMesh #%zu", i);
            if (ImGui::TreeNode(title)) {
                // ---- 几何信息 ----
                ImGui::Text("index range: %u .. %u  (%u indices)",
                            sub.index_start, sub.index_start + sub.index_count,
                            sub.index_count);
                ImGui::Text("triangle count: %u", sub.index_count / 3);
                ImGui::Text("material index: %d", sub.material.material_index);

                // ---- 子网格变换 ----
                if (ImGui::TreeNode("Transform (submesh local)")) {
                    glm::mat4& m = sub.local_transform;
                    // 平移 = 第 3 列 xyz
                    float pos[3] = {m[3].x, m[3].y, m[3].z};
                    if (ImGui::DragFloat3("position", pos, 0.01f)) {
                        m[3].x = pos[0]; m[3].y = pos[1]; m[3].z = pos[2];
                    }
                    // 缩放 = 各列长度
                    float scl[3] = {
                        glm::length(glm::vec3(m[0])),
                        glm::length(glm::vec3(m[1])),
                        glm::length(glm::vec3(m[2]))
                    };
                    if (ImGui::DragFloat3("scale", scl, 0.01f, 0.01f)) {
                        for (int c = 0; c < 3; ++c) {
                            const float len = glm::length(glm::vec3(m[c]));
                            if (len > 1e-6f) {
                                const float s = scl[c] / len;
                                m[c].x *= s; m[c].y *= s; m[c].z *= s;
                            }
                        }
                    }
                    ImGui::TreePop();
                }

                // ---- 材质 (内嵌, 每个 submesh 独立) ----
                if (ImGui::TreeNode("Material")) {
                    PBRMaterialComponent& pbr = sub.material;

                    ImGui::ColorEdit4("base color", &pbr.base_color_factor.x);
                    ImGui::ColorEdit3("emissive", &pbr.emissive_factor.x);
                    ImGui::DragFloat("metallic", &pbr.metallic_factor, 0.01f, 0.0f, 1.0f);
                    ImGui::DragFloat("roughness", &pbr.roughness_factor, 0.01f, 0.0f, 1.0f);
                    ImGui::DragFloat("normal scale", &pbr.normal_scale, 0.01f, 0.0f, 4.0f);
                    ImGui::DragFloat("occlusion", &pbr.occlusion_strength, 0.01f, 0.0f, 1.0f);
                    ImGui::DragFloat("alpha cutoff", &pbr.alpha_cutoff, 0.01f, 0.0f, 1.0f);
                    ImGui::Checkbox("double sided", &pbr.double_sided);

                    // 贴图槽 (每个 submesh 独立)
                    ImGui::Separator();
                    ImGui::TextDisabled("Textures");

                    struct SlotRow {
                        const char* label;
                        std::string* path;
                        uint32_t slot;
                    };
                    SlotRow rows[5] = {
                        {"base color", &pbr.base_color_texture, 0},
                        {"metallic-roughness", &pbr.metallic_roughness_texture, 1},
                        {"normal", &pbr.normal_texture, 2},
                        {"occlusion", &pbr.occlusion_texture, 3},
                        {"emissive", &pbr.emissive_texture, 4},
                    };
                    for (uint32_t r = 0; r < 5; ++r) {
                        SlotRow& row = rows[r];
                        if (ImGui::TreeNode(row.label)) {
                            char buf[256];
                            std::snprintf(buf, sizeof(buf), "%s", row.path->c_str());
                            if (ImGui::InputText("path", buf, sizeof(buf))) {
                                *row.path = buf;
                            }
                            ImGui::SameLine();
                            std::string btn_id = "Browse##" + std::to_string(r);
                            if (ImGui::Button(btn_id.c_str())) {
                                const std::string picked =
                                    openFileDialog("选择贴图", FileFilters::Image(), "png");
                                if (!picked.empty()) {
                                    *row.path = toProjectRelative(picked);
                                }
                            }
                            std::string load_id = "Load##" + std::to_string(r);
                            if (ImGui::Button(load_id.c_str()) && pbr.material_index >= 0) {
                                m_render_resource->setMaterialTexture(pbr.material_index,
                                                                      row.slot, *row.path);
                            }
                            ImGui::TreePop();
                        }
                    }

                    ImGui::TreePop();
                }

                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }
    void UIPass::drawReflectiveComponent(entt::registry& registry, entt::entity entity,
                                         const char* component_type, bool default_open) {
        // 用组件名 -> 指针的映射找到实例, 再交给反射系统渲染字段
        if (std::strcmp(component_type, "NameComponent") == 0) {
            if (auto* p = registry.try_get<NameComponent>(entity)) {
                ReflectionImGui::drawFields(component_type, p, component_type, default_open);
            }
        } else if (std::strcmp(component_type, "TransformComponent") == 0) {
            if (auto* p = registry.try_get<TransformComponent>(entity)) {
                ReflectionImGui::drawFields(component_type, p, component_type, default_open);
            }
        } else if (std::strcmp(component_type, "CameraComponent") == 0) {
            if (auto* p = registry.try_get<CameraComponent>(entity)) {
                ReflectionImGui::drawFields(component_type, p, component_type, default_open);
            }
        } else if (std::strcmp(component_type, "LightComponent") == 0) {
            if (auto* p = registry.try_get<LightComponent>(entity)) {
                ReflectionImGui::drawFields(component_type, p, component_type, default_open);
            }
        } else if (std::strcmp(component_type, "AmbientLightComponent") == 0) {
            if (auto* p = registry.try_get<AmbientLightComponent>(entity)) {
                ReflectionImGui::drawFields(component_type, p, component_type, default_open);
            }
        } else if (std::strcmp(component_type, "VisibilityComponent") == 0) {
            if (auto* p = registry.try_get<VisibilityComponent>(entity)) {
                ReflectionImGui::drawFields(component_type, p, component_type, default_open);
            }
        } else if (std::strcmp(component_type, "StaticMeshComponent") == 0) {
            if (auto* p = registry.try_get<StaticMeshComponent>(entity)) {
                // 反射显示配方字段, 面板内追加 submesh 列表 (每个含可编辑材质)
                ReflectionImGui::drawFields(component_type, p, component_type, default_open,
                                            [this, entity]() { buildSubMeshList(entity); });
            }
        } else if (std::strcmp(component_type, "ReflectionTestComponent") == 0) {
            if (auto* p = registry.try_get<ReflectionTestComponent>(entity)) {
                ReflectionImGui::drawFields(component_type, p, component_type, default_open);
            }
        } else if (std::strcmp(component_type, "RigidBodyComponent") == 0) {
            if (auto* p = registry.try_get<RigidBodyComponent>(entity)) {
                ReflectionImGui::drawFields(component_type, p, component_type, default_open);
            }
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












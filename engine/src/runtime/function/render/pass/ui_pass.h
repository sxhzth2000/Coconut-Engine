//
// UI pass (ImGui overlay)
//
// 使用 ImGui 的 GLFW + Vulkan backend 在最终画面上叠加调试 UI。
// 该 pass 在 MainCameraPass 之后执行, 负责把 swapchain image 的布局从
// ColorAttachmentOptimal 转换到 PresentSrcKHR。
//

#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.hpp>
#include <entt/entt.hpp>

#include "runtime/function/render/pipeline/render_pass.h"

namespace Coconut {

    class RenderScene;
    class RenderResource;
    struct RigidBodyComponent;

    // 每帧从 RenderPipeline 传入的统计数据
    struct UIRenderStats
    {
        uint32_t width{0};
        uint32_t height{0};
        uint32_t draw_calls{0};
        // 其中走 forward lighting 的透明 draw call 数量
        uint32_t transparent_draw_calls{0};
        uint32_t vertex_count{0};
        uint32_t triangle_count{0};
        // ECS 实体数量
        uint32_t entity_count{0};
        float    fps{0.0f};
        float    frame_time_ms{0.0f};
        float    total_time{0.0f};
        glm::vec3 camera_position{0.0f};
    };

    // UI 中可调节的渲染参数, 由 RenderPipeline 在下一帧读取
    struct UIRenderSettings
    {
        float camera_orbit_speed = 0.45f;
        float light_intensity    = 3.2f;
        float ambient_intensity  = 0.16f;
        // 方向光传播方向 (与 LightComponent.direction 一致)
        glm::vec3 sun_direction{-0.35f, -1.0f, -0.55f};
        // 透明材质的目标等效不透明度:
        //   0 = 完全透明, 1 = 完全不透明
        // 直接对应最终观感 (双面材质两遍混合后的结果), 由 shader 反解单遍 alpha。
        float glass_opacity      = 0.11f;
        bool  show_imgui_demo    = false;
        // 显示 ECS 组件检视器
        bool  show_scene_inspector = true;
        // 显示资源系统面板
        bool  show_asset_panel   = false;
        // 帧率上限 (0 = 不限制)
        float target_frame_rate  = 0.0f;
    };

    class UIPass : public RenderPass {
    public:
        UIPass() = default;

        ~UIPass() override;

        void init(const RenderPassInitInfo* info) override final;

        // 关闭 ImGui backend 并释放本 pass 的 Vulkan 资源。
        // 必须在 RHI 销毁 (device 仍在) 之前调用; 可重复调用。
        void destroy();

        // swapchain 重建后重建 framebuffer 与 render pass。
        // ImGui backend 的 ImageCount 也要同步更新。
        void recreateSwapchainResources();

        // 每帧在场景逻辑之前调用: 推进 ImGui NewFrame, 使 WantCapture 为当前帧状态。
        // InputSystem 必须在这之后 update(), 才能正确路由输入。
        void beginFrame();

        void draw(uint32_t current_swapchain_image_index, const UIRenderStats& stats,
                  UIRenderSettings& settings);

        // 绑定 ECS 世界 (由 RenderSystem 注入), 供场景检视器使用
        void setRenderScene(RenderScene* render_scene) { m_render_scene = render_scene; }

        // 绑定渲染资源 (追加图元时需要), 由 RenderPipeline 注入
        void setRenderResource(RenderResource* render_resource) {
            m_render_resource = render_resource;
        }

    private:
        void setupRenderPass();

        void setupFramebuffers();

        void initImGui();

        void shutdownImGui();

        void buildUI(const UIRenderStats& stats, UIRenderSettings& settings);

        // ECS 组件检视器: 实体列表 + 选中实体的组件属性编辑
        void buildSceneInspector();

        // 资源系统面板: 缓存状态 / 引用计数 / 加载耗时 / 热重载
        void buildAssetPanel();

        // 场景存取栏: 保存/加载 .cscene
        void buildSceneToolbar();

        // 添加实体菜单 (从已有网格/材质中挑选)
        void buildAddEntityMenu();

        // 物理控制面板 (重力 / 播放暂停 / 单步 / 演示物体)
        void buildPhysicsSection();

        // 添加物理演示图元实体 (带 RigidBodyComponent)
        void addPhysicsEntity(GeometryType type, bool dynamic, const glm::vec3& position);

        // 按实体现有 StaticMesh 配方推断并挂上 RigidBodyComponent
        void attachRigidBodyComponent(entt::entity entity);

        // 添加一个内置图元实体 (立方体/球/...)
        // rigid_body 非空时同时挂上刚体组件
        void addPrimitiveEntity(GeometryType type, const RigidBodyComponent* rigid_body = nullptr);

        // 动态加载外部模型 (glTF/glb) 并创建实体
        void loadModel(const std::string& path);

        // 单个实体的组件编辑区
        void buildEntityComponents(entt::entity entity);

        // StaticMesh 面板内展开显示所有 submesh (每个含变换 + 可编辑材质/贴图)
        void buildSubMeshList(entt::entity entity);

        // 骨骼组件面板: 关节树 + 局部 TRS 编辑 + 重置绑定姿态
        void buildSkeletonPanel(entt::entity entity);

        // Lua 脚本组件面板: 脚本路径 / 热重载 / 运行状态 / 错误信息 / 移除
        void buildLuaScriptPanel(entt::entity entity);

        // 首次运行 (无 imgui.ini) 时建立默认停靠布局;
        // 之后布局由 imgui.ini 持久化, 用户拖动窗口后会被记住。
        void setupDefaultLayout();

        // 处理拖放进窗口的文件 (按扩展名分流: 模型 / 环境贴图 / 场景 / 图片)
        void handleDroppedFiles();

        // 把绝对路径转成相对工程根的路径 (便于场景序列化携带)
        std::string toProjectRelative(const std::string& absolute_path) const;

        // 取路径的小写扩展名 (含点, 如 ".gltf")
        std::string toLowerExtension(const std::string& path) const;

        // 用反射渲染一个组件 (按组件类型名查实例)
        void drawReflectiveComponent(entt::registry& registry, entt::entity entity,
                                     const char* component_type, bool default_open);

    private:
        std::vector<vk::Framebuffer> m_swap_chain_framebuffers;
        bool                         m_imgui_initialized{false};

        RenderScene* m_render_scene{nullptr};
        RenderResource* m_render_resource{nullptr};
        // 当前选中的实体 (entt::null 表示未选中)
        entt::entity m_selected_entity{entt::null};
        // 实体列表过滤
        char m_entity_filter[128]{"\0"};
        bool m_filter_transparent_only{false};

        // 场景文件路径 (保存/加载用, 可在 UI 中编辑)
        char m_scene_path[256]{"assert/scene.cscene"};
        // 外部模型路径 (动态加载)
        char m_model_path[256]{"assert/characters/Monster/Monster.glb"};

        // 环境贴图路径 (HDR/EXR, equirectangular)
        char m_env_map_path[256]{"assert/grasslands_sunset_1k.exr"};
        // 上一次操作的状态提示
        std::string m_scene_status;
    };

}  // namespace Coconut

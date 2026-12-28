//
// UIPass (ImGui overlay)
//
// 使用 ImGui 的 GLFW + Vulkan backend 在最终画面上叠加调试 UI。
// 该 pass 在 MainCameraPass 之后执行, 负责把 swapchain image 的布局从
// ColorAttachmentOptimal 转换到 PresentSrcKHR。
//
// 面板实现按文件拆分 (pass/ui/):
//   ui_file_drop.cpp      窗口拖放分流 (模型 / 环境贴图 / 场景 / 图片)
//   ui_scene_io.cpp       主窗口 "Scene & Model" 区: 场景存取 / 模型加载 / 环境贴图
//   ui_main_window.cpp    主窗口: 统计 / 渲染设置 / 透明材质 / 物理 / 时间 / 面板开关
//   ui_scene_panel.cpp    场景检视器: 实体列表 / 工具栏 / 组件编辑
//   ui_mesh_panel.cpp     模型加载 / 内置图元创建 / SubMesh 材质编辑
//   ui_physics_panel.cpp  物理控制面板 / 刚体挂载
//   ui_skeleton_panel.cpp 骨骼树与关节姿态
//   ui_script_panel.cpp   Lua 脚本组件
//   ui_asset_panel.cpp    资源系统面板
//

#pragma once

#include <cstdint>
#include <string>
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
        // ---- pass 生命周期 (ui_pass.cpp) ----
        void setupRenderPass();

        void setupFramebuffers();

        void initImGui();

        void shutdownImGui();

        // 首次运行 (无 imgui.ini) 时建立默认停靠布局;
        // 之后布局由 imgui.ini 持久化, 用户拖动窗口后会被记住。
        void setupDefaultLayout();

        // ---- 每帧 UI 编排 (ui_pass.cpp) ----
        void buildUI(const UIRenderStats& stats, UIRenderSettings& settings);

        // 主窗口 "Coconut Engine": 统计 / 场景 IO / 渲染设置 / 透明材质 / 物理 / 时间 / 面板开关
        void buildMainWindow(const UIRenderStats& stats, UIRenderSettings& settings);

        // ---- 独立面板 ----
        // 场景检视器 (ui_scene_panel.cpp): 实体列表 + 选中实体的组件编辑
        void buildSceneInspector();

        // 资源系统面板 (ui_asset_panel.cpp): 缓存状态 / 引用计数 / 加载耗时 / 热重载
        void buildAssetPanel();

        // ---- 场景 / 模型 IO (ui_scene_io.cpp) ----
        // 主窗口 "Scene & Model" 区: 场景文件 / 模型文件 / 状态提示
        void buildSceneIoSection();

        // 保存/加载 .cscene; 成功与否都会更新 m_scene_status
        bool saveSceneToPath(const std::string& path);

        // 加载 .cscene 并同步状态: 请求几何重建、兜底场景实体、恢复环境贴图
        bool loadSceneFromPath(const std::string& path);

        // 加载环境贴图 (EXR/HDR) 并更新路径与状态提示
        bool setEnvironmentMap(const std::string& path);

        // 动态加载外部模型 (glTF/glb) 并创建实体 (ui_mesh_panel.cpp)
        void loadModel(const std::string& path);

        // 添加一个内置图元实体 (立方体/球/...) (ui_mesh_panel.cpp)
        //   rigid_body     : 非空时同时挂上刚体组件
        //   spawn_position : 非空时用它作为初始位置, 否则按图元类型取默认位置
        void addPrimitiveEntity(GeometryType type, const RigidBodyComponent* rigid_body = nullptr,
                                const glm::vec3* spawn_position = nullptr);

        // ---- 场景检视器内部 (ui_scene_panel.cpp) ----
        // 切换选中实体: 结束上一个实体可能残留的 Lua 路径编辑状态并触发重载
        void selectEntity(entt::entity entity);

        // 工具栏: Add 菜单 + Duplicate + Remove
        void buildEntityToolbar();

        // Add 弹出菜单内容 (子菜单按类别分组)
        void buildAddEntityMenu();

        // 单个实体的组件编辑区
        void buildEntityComponents(entt::entity entity);

        // StaticMesh 面板内展开显示所有 submesh (每个含变换 + 可编辑材质/贴图) (ui_mesh_panel.cpp)
        void buildSubMeshList(entt::entity entity);

        // 骨骼组件面板: 关节树 + 局部 TRS 编辑 + 重置绑定姿态 (ui_skeleton_panel.cpp)
        void buildSkeletonPanel(entt::entity entity);

        // Lua 脚本组件面板: 脚本路径 / 热重载 / 运行状态 / 错误信息 / 移除 (ui_script_panel.cpp)
        void buildLuaScriptPanel(entt::entity entity);

        // ---- 物理 (ui_physics_panel.cpp) ----
        // 物理控制面板 (重力 / 播放暂停 / 单步 / 演示物体)
        void buildPhysicsSection();

        // 添加物理演示图元实体 (带 RigidBodyComponent)
        void addPhysicsEntity(GeometryType type, bool dynamic, const glm::vec3& position);

        // 按实体现有 StaticMesh 配方推断并挂上 RigidBodyComponent
        void attachRigidBodyComponent(entt::entity entity);

        // ---- 窗口拖放 (ui_file_drop.cpp) ----
        // 处理拖放进窗口的文件 (按扩展名分流: 模型 / 环境贴图 / 场景 / 图片)
        void handleDroppedFiles();

        // 把绝对路径转成相对工程根的路径 (便于场景序列化携带)
        std::string toProjectRelative(const std::string& absolute_path) const;

        // 取路径的小写扩展名 (含点, 如 ".gltf")
        std::string toLowerExtension(const std::string& path) const;

    private:
        std::vector<vk::Framebuffer> m_swap_chain_framebuffers;
        bool                         m_imgui_initialized{false};
        // 默认停靠布局只应用一次 (之后由 imgui.ini 接管)
        bool                         m_default_layout_applied{false};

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
        // 资源面板: 上一次 "Check hot reload" 的结果
        std::string m_asset_status;
    };

}  // namespace Coconut

# CoconutEngine

自建的 Vulkan 游戏引擎，使用 C++17 / Vulkan 1.2 / EnTT / ImGui 实现延迟渲染。

## 功能

- **延迟渲染**：单 render pass 三 subpass（G-Buffer → 延迟光照 → 前向透明），支持 PBR 材质
- **级联方向光阴影（CSM）**：4 级级联打包进 4096² D32 图集（2×2 tile，每级 2048²），
  按视图空间深度做 practical split、级联交界混合；硬件比较采样（`sampler2DShadow`）+ 5×5 固定核 PCF
- **IBL 环境光照**：EXR/HDR 环境贴图（OpenEXR 解码），间接漫反射 + 镜面反射，equirect 采样
- **ECS 场景**：实体只有 Name / Transform / StaticMesh 三个组件；StaticMesh 内嵌
  多个 SubMesh，每个 SubMesh 有自己的局部变换与材质（PBR 参数 + 贴图）
- **运行时场景编辑**：ImGui 停靠界面（布局持久化到 `imgui.ini`），组件检查器中
  展开 StaticMesh 的 SubMeshes 列表，逐个编辑变换与材质
- **可换纹理**：每个 SubMesh 独立指定 5 个 PBR 贴图槽位（base color / MR / normal / occlusion / emissive）
- **纹理采样**：上传时生成完整 mip 链（sRGB 贴图在线性空间下采样），线性采样器开启各向异性过滤，地板等掠射面不再出现摩尔纹走样
- **窗口**：默认以桌面分辨率无边框全屏启动（`WindowCreateInfo::is_fullscreen = false` 可切回 1280×720 窗口）
- **文件拖放 & 浏览**：拖文件进窗口自动按类型分流（模型 / EXR / 场景 / 贴图）；各处路径输入框带 `...` 按钮调用系统文件对话框
- **场景持久化**：`.cscene`（JSON）存组件与几何来源配方，`.casset`（二进制）存网格/贴图，保存/加载/重启恢复
- **内置示例场景**：`assert/scene.cscene`（夕阳雕塑广场）——大理石胸像与石座、木桌与发光提灯、
  多组盆栽/蕨类/苔藓石块、环绕胸像的 Lua 光球，以及带骨骼动画的角色 Fox / Monster；
  第三方资源均为 Poly Haven（CC0）/ Khronos（CC0 / CC-BY），来源与许可记录在各资源目录的 `CREDITS.txt`
- **资源系统**：glTF/glb 导入、运行时缓存、内置图元（Cube/Sphere/Plane/Cylinder/Capsule）
- **反射系统**：基于 libclang 的代码生成，组件字段自动映射到 ImGui 控件与 JSON 序列化
- **动态模型加载**：运行时追加外部 glTF 模型，自动上传贴图、创建材质
- **简单物理系统**：基于 Jolt 的刚体物理，`RigidBodyComponent` 支持 Static / Dynamic / Kinematic
  与 Box / Sphere / Capsule / Cylinder 碰撞体，固定 60Hz 步进并回写 `TransformComponent`

## 实现方案

### 渲染管线

```
glTF / 图元 → G-Buffer pass → Deferred lighting pass → Forward transparent pass → ImGui → 屏幕
```

| subpass | 作用 |
| --- | --- |
| 0 G-Buffer | 写入 3 张 G-Buffer（法线+AO / metallic+roughness / albedo）+ 深度 |
| 1 Deferred lighting | 读取 G-Buffer，PBR 光照 + tone mapping |
| 2 Forward | 透明材质（BLEND）alpha 混合，深度测试复用深度附件 |

- 3 帧在飞（`k_max_frames_in_flight = 3`），每帧独立 command buffer / fence / 信号量
- 全局 storage buffer 通过 dynamic offset 传递 per-frame 数据 + 每个 draw call 的 model matrix
- 缺失贴图退化为 1x1 默认贴图，shader 无需分支

### 环境光照（IBL）

- **EXR/HDR 解码**：OpenEXR（`OpenEXR::OpenEXR`）读取 equirectangular EXR，支持全部压缩（含 DWAA/DWAB）
- **HDR 纹理上传**：float RGBA → `R16G16B16A16_SFLOAT`，线性空间保留高动态范围
- **shader 采样**：
  - 间接漫反射 = `albedo × sampleEnv(N)`（沿法线采样，近似 irradiance）
  - 间接镜面 = `sampleEnv(mix(R, N, roughness²)) × envBRDFApprox(...)`
  - 金属材质无漫反射项；`occlusion` 作用于两者
- **descriptor**：deferred lighting set 的 binding 5 绑定环境贴图；未加载时绑定 1x1 黑图，退化为常数环境项
- **更新机制**：`_environment_generation` 计数，变化时由
  `MainCameraPass::updateRuntimeDescriptors()` 重绑——该方法由 RenderPipeline 在
  **命令录制之前**调用（不能在 `draw()` 里更新 descriptor，否则触发
  `VUID-vkUpdateDescriptorSets-None-03047`：set in use by pending command buffer）。
  重绑前先 `waitIdle()`。
- 背景（`depth >= 1.0`）直接采样环境贴图作为天空，便于验证 IBL 绑定是否生效
- 启动时自动加载 `assert/grasslands_sunset_1k.exr`；UI 可改路径、调强度

> EXR 解码使用 vcpkg 的 **OpenEXR**（`find_package(OpenEXR CONFIG REQUIRED)`，
> 链接 `OpenEXR::OpenEXR`，依赖 `Imath`）。选它是因为要读的 EXR 用了
> **DWAA 压缩**（compression=8），tinyexr 明确标注 DWAA/DWAB "Not yet supported"，
> 无法解码；OpenEXR 官方库支持全部压缩方式。
> 解码结果统一为 RGBA float，非法线/粗糙度等线性贴图转 8-bit 上传。

**vcpkg 依赖**（需手动安装到 vcpkg）：`vulkan`、`spdlog`、`glfw3`、`openexr`。
其余第三方（imgui-docking、ImGuizmo、entt、nlohmann/json、VulkanMemoryAllocator、Jolt、Lua 5.4）
已 vendored 在 `engine/3rdparty/`，无需额外安装。
构建时 vcpkg 的 applocal 会自动把 OpenEXR 的 DLL 复制到可执行文件旁。

### 简单物理系统 (Jolt)

- **后端**：`engine/3rdparty/Jolt` 以静态库接入（仅纯 CPU 物理，关闭 Compute / ObjectStream / 调试渲染），
  封装在 `runtime/function/physics/physics_system.*`，由 `RenderSystem` 拥有并在每帧渲染前更新
- **组件**：`RigidBodyComponent`（`rigid_body_component.h`）保存运动类型、碰撞体形状与尺寸、质量、
  摩擦/弹性、阻尼、重力倍率、初始速度；组件与其他组件一样参与反射 UI、场景存取和实体复制
- **ECS 同步**：实体的新增/删除/组件变化会在下一帧自动创建/更新/销毁 Jolt 刚体；
  动态刚体的模拟结果写回 `TransformComponent.position/rotation`，静态与运动学刚体由 Transform 驱动
  （在 Inspector 直接改动态刚体的 Transform 会被当作"传送"应用到物理刚体并清零速度）
- **步进**：60Hz 固定步长累加器，单帧最多 4 个子步；可在 UI 暂停、单步推进
- **编辑器**：主窗口 `Physics (Jolt)` 面板可调重力、暂停/单步，并一键添加演示用的落体方块/球与静态地面；
  Scene Inspector 中选中带 `StaticMeshComponent` 的实体后点击 `Add RigidBody` 即可挂上刚体
  （会根据图元配方自动推断碰撞体形状与尺寸）
- **场景持久化**：`.cscene` 的 `components.RigidBodyComponent` 保存/恢复全部刚体参数

### ECS

- `entt::registry` 持有于 `RenderScene`
- 组件是 POD（`res_type/components/`），系统遍历 `registry.view<T...>()` 批量处理
- 每帧 `collectDrawCalls()` 从 ECS 收集绘制列表，替代静态 glTF 遍历

### 换纹理（SubMesh 内嵌材质）

材质不再作为独立组件挂在实体上，而是**内嵌在每个 SubMesh 里**，因此每个子网格
可以独立设置材质参数与贴图，互不影响。

- UI 中选中实体 → `StaticMeshComponent` 面板 → `SubMeshes (N meshes)`：
  展开每个子网格，各有独立的 Transform / Material 编辑区
- Material 区可改：base color / emissive / metallic / roughness / normal scale /
  occlusion / alpha cutoff / double sided，以及 5 个贴图槽
- 贴图：输入路径或点 Browse → Load，`setMaterialTexture()` 加载图片 → 上传 GPU →
  换绑 `vk::ImageView` → 下一帧 `refreshMaterialDescriptors()` 重建 descriptor 生效
- 空路径 = 默认贴图（白/黑/平面法线）

### 场景序列化（纹理 + 环境贴图）

`.cscene`（JSON）完整保存可编辑状态：

| 内容 | 序列化 |
|---|---|
| 实体组件（Transform / StaticMesh 配方 + submeshes…） | ✅ |
| **每个 SubMesh 的材质参数与贴图路径** | ✅ 内嵌在 StaticMeshComponent 的 `submeshes[]` 里保存，加载时重新应用到 GPU |
| **环境贴图**（路径 + 强度） | ✅ 存到 `environment` 块，加载时恢复 |

**贴图重新加载的时序很关键**：必须发生在**几何重建之后**
（`rebuildGeometryFromRecipes()` 末尾调用 `applyTextureSlotsFromComponents()`），
因为几何重建会 `resetGpuGeometry()` 清空材质表再重建；若在重建前换绑贴图会被覆盖。
因此 UI Load / 拖放场景先 `requestGeometryRebuild()` 置标志，下一帧 tick 才重建几何
并重新加载贴图。环境贴图恢复独立进行（与几何无关）。

### 组件结构

实体只有 3 个核心组件：**NameComponent / TransformComponent / StaticMeshComponent**。

- `StaticMeshComponent` 记录几何来源配方（内置图元参数 / 外部模型路径），
  并内嵌 `submeshes[]`。每个 SubMesh 含：
  - 索引范围（指向 GPU 合并缓冲）
  - `local_transform`（子网格相对父实体的局部变换）
  - `material`（PBRMaterialComponent：材质参数 + 5 个贴图槽路径 + material_index）

旧的独立 `MeshComponent` / `MaterialComponent` / `SubMeshComponent` /
实体级 `PBRMaterialComponent` 已移除；材质下沉到 submesh 级，每个子网格可独立编辑。
渲染时 `draw_call.world_matrix = entity_world × submesh.local_transform`。

### ImGui 布局持久化

- `io.IniFilename = "imgui.ini"`：窗口位置、停靠（docking）、折叠状态自动保存/恢复
- `setupDefaultLayout()`：仅在 `imgui.ini` 不存在时（首次运行）用 `DockBuilder`
  建立默认布局（左主面板 / 右场景 / 下资源），之后由 ini 接管
- `DockBuilder` 作用于 `viewport->ID`，与 `DockSpaceOverViewport()` 保持一致

### 文件拖放与打开

**拖放**（`WindowSystem::dropCallback` → `UIPass::handleDroppedFiles`）：

| 拖入类型 | 行为 |
|---|---|
| `.gltf` / `.glb` | 加载模型并追加实体（走配方流程，可序列化） |
| `.exr` / `.hdr` | 换环境贴图（IBL） |
| `.cscene` | 加载场景（开头处执行，clear registry 安全） |
| `.png/.jpg/.tga/.bmp` | 换到选中实体的 Base Color 槽并立即生效 |

拖入的绝对路径会先经 `toProjectRelative()` 转成相对工程根路径，便于场景序列化携带。

**打开文件**：ImGui 核心库不含文件对话框，改用系统原生实现
（`runtime/core/base/file_dialog.cpp`，Win32 `GetOpenFileNameW`，零第三方依赖）。
场景 / 模型 / 环境贴图 / 5 个纹理槽的路径输入框旁都有 `...` 浏览按钮。

### 资源

- `.casset`：网格/贴图/材质的二进制缓存，首次导入后加速加载
- `.cscene`：场景结构与组件参数（JSON），只存几何来源配方不存顶点数据
- 几何来源配方：`StaticMeshComponent` 记录"内置图元 + 参数"或"外部模型 + 路径"，Load 时按配方重新生成

### 反射

- libclang 解析带 `REFLECTION_TYPE` 宏的头文件，生成字段访问器代码（`_generated/`）
- 运行时 `TypeMeta` 注册表提供类型/字段查询
- `ReflectionImGui` 按字段类型名自动选控件（float→DragFloat、vec3→DragFloat3 等）
- 组件字段改动自动同步到 ImGui 显示与 JSON 序列化

## 框架

```
引擎入口 Engine → RuntimeGlobalContext（log/window/time/input/resource/render 系统）
    → RenderSystem::tick()（每帧驱动）
        → 输入路由 → 相机控制 → 延迟渲染 → ImGui UI
```

**一帧生命周期**：

```
tick()
  flushPendingBufferDestroys()   // waitIdle 后释放上一帧待销毁资源
  syncMaterials()                 // CPU 组件 → GPU uniform 同步
  processPendingRebuild()         // 处理 UI 请求的几何重建（命令录制前）
  beginFrame()                    // ImGui NewFrame
  输入路由 / 相机控制
  deferredRender()
    preparePassData()             // 收集 draw calls、写 storage buffer
    MainCameraPass::draw()        // G-Buffer + 延迟光照 + 前向透明
    UIPass::draw()                // ImGui overlay
    submitRendering()             // submit + present
```

## 目录结构

```
CoconutEngine/
├── CMakeLists.txt              # 根构建配置
├── generate_reflection.bat     # 重新生成反射代码
├── README.md
├── engine/
│   ├── 3rdparty/               # imgui-docking / ImGuizmo / entt / json / Jolt / lua / VMA (源码)
│   ├── assert/                 # glTF 模型 / 贴图 / CREDITS.txt
│   │   ├── scene.cscene        # 默认示例场景 (仅目标不存在时复制到 exe 目录)
│   │   ├── characters/         # Monster / Fox / CesiumMan (glb)
│   │   ├── models/             # Poly Haven 道具 (potted_plant / marble_bust / Lantern / ...)
│   │   ├── textures/           # 地面/通用贴图
│   │   └── scripts/            # Lua 示例脚本 (spin / bob / orbit / orbit_bust)
│   ├── shaders/                # GLSL 源码 + 编译后的 SPIR-V
│   └── src/
│       ├── CMakeLists.txt
│       ├── precompile/         # 反射预编译配置 (precompile.json)
│       ├── template/           # 反射代码生成模板
│       ├── meta_parser/        # libclang 反射代码生成器（独立工具）
│       ├── _generated/         # 生成的反射/序列化代码（构建产物）
│       └── runtime/
│           ├── core/           # log / time / input / meta(反射) / base
│           ├── platform/       # 平台抽象
│           ├── editor/         # 入口 main + scene_serializer(_components / _internal.h)
│           ├── function/
│           │   ├── global/     # RuntimeGlobalContext 系统聚合
│           │   ├── camera/     # CameraController
│           │   ├── physics/    # physics_system / physics_system_impl / physics_jolt_helpers.h
│           │   ├── script/     # lua_system / lua_entity_api
│           │   └── render/
│           │       ├── render_system.*       # 渲染系统入口（每帧驱动）
│           │       ├── common/               # render_type / render_mesh / render_common
│           │       ├── rhi/                  # RHI 接口 (rhi.* / rhi_struct.h)
│           │       │   └── vulkan/           # vulkan_rhi_* (context/swapchain/pipeline/resource/command)
│           │       ├── pipeline/             # render_pipeline(_base) / render_pass(_base)
│           │       ├── pass/                 # main_camera_pass(_pipeline/_descriptors/_draw/_pipelines)
│           │       │   │                     # + direct_light_shadow_pass / ui_pass
│           │       │   └── ui/               # ui_internal.h / main_window / scene_io / file_drop
│           │       │                         # + asset / scene / mesh / physics / skeleton / script panel
│           │       ├── resource/             # render_resource(_base/_geometry/_texture/_material) + gltf_loader_*
│           │       └── scene/                # render_scene (ECS 世界)
│           └── resource/
│               ├── asset_manager/   # 资源加载/缓存/序列化
│               ├── primitives/      # 内置图元生成
│               └── res_type/
│                   ├── components/  # ECS 组件（反射标注）+ skeleton_component / skeleton_animation
│                   └── data/        # Geometry 等数据类型
```

**源码组织约定**：

- 类过大时按职责拆多个编译单元，仍定义同一类的成员函数：
  `xxx.cpp` 放生命周期与对外接口，`xxx_pipeline.cpp` / `xxx_descriptors.cpp` / `xxx_draw.cpp` /
  `xxx_pipelines.cpp` 等按子系统分；`render_resource` 拆 `_geometry` / `_texture` / `_material`；
  `ui_pass` 的各个面板拆到 `pass/ui/ui_*_panel.cpp`；`gltf_loader` 拆 `_materials` / `_meshes` / `_animation`。
- 模块内共享的辅助函数放 `xxx_internal.h` 或 `xxx_utils.h`，用 `namespace xxx_detail` + `inline`
  定义，头文件只声明不定义的东西不进 `inline`，避免 ODR 冲突。
- 渲染模块内部 include 一律写完整路径：`runtime/function/render/<子目录>/<文件>.h`。

## 构建与运行

```bash
cmake -S . -B cmake-build-debug-visual-studio -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
cmake --build cmake-build-debug-visual-studio
# 可执行文件: cmake-build-debug-visual-studio/engine/src/runtime/editor/CoconutEngine[.exe]
```

资源（assert/、shaders/）会在构建时自动复制到构建目录，运行时用相对路径访问。
构建目录里已有的 `assert/scene.cscene` 不会被覆盖（它属于运行时存档）；只有目标不存在时
才把 `engine/assert/scene.cscene` 作为初始默认场景复制过去。想恢复默认场景时，删除构建目录
`assert/scene.cscene` 再构建，或在 UI 的 Scene file 里手动 Load `engine/assert/scene.cscene`。

### 反射代码生成（可选）

`engine/src/_generated/` 已包含生成好的反射/序列化代码，**日常构建不需要重新生成**。
只有修改了带 `REFLECTION_TYPE` 宏的组件字段时才需要：

1. 下载 LLVM/Clang 预编译包，解压到
   `engine/src/meta_parser/3rd_party/LLVM/`（该目录不入库，见 .gitignore 说明）
2. 构建 `CoconutMetaParser` target
3. 运行 `generate_reflection.bat`

## 相关文档

- [反射系统实现原理](反射系统实现原理.md)


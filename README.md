# CoconutEngine

自建的 Vulkan 游戏引擎，使用 C++17 / Vulkan 1.2 / EnTT / ImGui 实现延迟渲染。

## 功能

- **延迟渲染**：单 render pass 三 subpass（G-Buffer → 延迟光照 → 前向透明），支持 PBR 材质
- **IBL 环境光照**：EXR/HDR 环境贴图（OpenEXR 解码），间接漫反射 + 镜面反射，equirect 采样
- **ECS 场景**：基于 EnTT，实体/组件/系统分离，运行时增删实体即时生效
- **运行时场景编辑**：ImGui 停靠界面（布局持久化到 `imgui.ini`），实体列表、组件检查器、几何/材质/灯光编辑
- **可换纹理**：材质面板内直接指定 5 个 PBR 贴图槽位（base color / MR / normal / occlusion / emissive），自动创建专属材质避免影响其他实体
- **文件拖放 & 浏览**：拖文件进窗口自动按类型分流（模型 / EXR / 场景 / 贴图）；各处路径输入框带 `...` 按钮调用系统文件对话框
- **场景持久化**：`.cscene`（JSON）存组件与几何来源配方，`.casset`（二进制）存网格/贴图，保存/加载/重启恢复
- **资源系统**：glTF/glb 导入、运行时缓存、内置图元（Cube/Sphere/Plane/Cylinder/Capsule）
- **反射系统**：基于 libclang 的代码生成，组件字段自动映射到 ImGui 控件与 JSON 序列化
- **动态模型加载**：运行时追加外部 glTF 模型，自动上传贴图、创建材质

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
- **HDR 纹理上传**：float RGBA → `R16G16B16A16_SFLOAT`，线性空间保留高动态范围- **shader 采样**：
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
其余第三方（imgui-docking、ImGuizmo、entt、nlohmann/json、VulkanMemoryAllocator）
已 vendored 在 `engine/3rdparty/`，无需额外安装。
构建时 vcpkg 的 applocal 会自动把 OpenEXR 的 DLL 复制到可执行文件旁。

### ECS

- `entt::registry` 持有于 `RenderScene`
- 组件是 POD（`res_type/components/`），系统遍历 `registry.view<T...>()` 批量处理
- 每帧 `collectDrawCalls()` 从 ECS 收集绘制列表，替代静态 glTF 遍历

### 换纹理（实体级材质独立化）

- **贴图槽内置于 `PBRMaterialComponent`**：5 个 `std::string` 路径字段与 PBR 参数
  同属一个组件，UI 中合并成一个 Material 面板（参数在上、Textures 区在下）
- UI 里改路径 → 点 `Load`：
  1. `ensureEntityMaterial(entity)`：若材质被多个实体共用，深拷贝出**专属材质**
     （重新分配 uniform buffer，descriptor 置空），并把实体与 `SubMeshEntry`
     都指向新材质索引
  2. `setMaterialTexture(mat, slot, path)`：加载图片 → 上传 GPU →
     换绑对应 `vk::ImageView`；旧 descriptor set 入延迟销毁队列
  3. 下一帧 `refreshMaterialDescriptors()` 重建 descriptor，新贴图生效
- 模型实体（多 submesh）换纹理时遍历所有 `SubMeshComponent::entries` 的材质，全部应用
- 空的路径 = 恢复默认贴图（白/黑/平面法线）
- 反射 UI 通过 `drawFields(..., skip_suffix="_texture")` 跳过这些路径字段，
  由 `buildTextureSlots()` 提供带按钮的专用控件，避免重复显示

### 场景序列化（纹理 + 环境贴图）

`.cscene`（JSON）完整保存可编辑状态：

| 内容 | 序列化 |
|---|---|
| 实体组件（Transform / Mesh / PBR 参数 / StaticMesh 配方…） | ✅ |
| **PBR 贴图路径**（5 个 `*_texture` 字段） | ✅ 存文件路径，加载时经 `applyTextureSlotsFromComponents()` 重新加载到 GPU |
| **环境贴图**（路径 + 强度） | ✅ 存到 `environment` 块，加载时恢复 |

**贴图槽重新加载的时序很关键**：它必须发生在**几何重建之后**
（`rebuildGeometryFromRecipes()` 末尾调用），因为几何重建会 `resetGpuGeometry()`
清空材质表再重建；若在重建前就换绑贴图，会被重建覆盖。
因此：
- UI Load / 拖放场景：先 `requestGeometryRebuild()` 置标志
- 下一帧 tick：`processPendingRebuild()` → `rebuildGeometryFromRecipes()`
  （重建几何 + 换绑贴图，两者顺序正确）
- 环境贴图恢复独立进行（与几何无关）

`applyTextureSlotsFromComponents()` 对两种实体分别处理：
- **内置图元**：材质在 `MaterialComponent` 上，先 `ensureEntityMaterial()` 独立化再换绑
- **模型**：材质在 `SubMeshComponent::entries` 里（每个 submesh 一个），直接逐个换绑

> **关键 bug 修复**：`RenderScene::attachMaterial()` 之前用
> `emplace_or_replace<PBRMaterialComponent>` 覆盖整个 PBR 组件，会把反序列化
> 恢复的贴图路径字段清空。现在改为**先 try_get 检查已有组件**，只更新材质参数、
> 保留贴图路径字段，这样几何重建后贴图槽信息不丢失。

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
│   ├── 3rdparty/               # imgui-docking / ImGuizmo / entt / json (源码)
│   ├── assert/                 # glTF 模型 / 贴图 / .casset / .cscene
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
│           ├── editor/         # 入口 main + 场景序列化 (scene_serializer)
│           ├── function/
│           │   ├── global/     # RuntimeGlobalContext 系统聚合
│           │   ├── camera/     # CameraController
│           │   └── render/
│           │       ├── interface/vulkan/  # RHI / Vulkan 封装
│           │       ├── pass/              # main_camera_pass / ui_pass
│           │       ├── render_scene.*     # ECS 世界
│           │       ├── render_resource.*  # GPU 资源 + 几何重建
│           │       └── render_pipeline.*  # 每帧驱动
│           └── resource/
│               ├── asset_manager/   # 资源加载/缓存/序列化
│               ├── primitives/      # 内置图元生成
│               └── res_type/
│                   ├── components/  # ECS 组件（反射标注）
│                   └── data/        # Geometry 等数据类型
```

## 构建与运行

```bash
cmake -S . -B cmake-build-debug-visual-studio -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
cmake --build cmake-build-debug-visual-studio
# 可执行文件: cmake-build-debug-visual-studio/engine/src/runtime/editor/CoconutEngine[.exe]
```

资源（assert/、shaders/）会在构建时自动复制到构建目录，运行时用相对路径访问。

### 反射代码生成（可选）

`engine/src/_generated/` 已包含生成好的反射/序列化代码，**日常构建不需要重新生成**。
只有修改了带 `REFLECTION_TYPE` 宏的组件字段时才需要：

1. 下载 LLVM/Clang 预编译包，解压到
   `engine/src/meta_parser/3rd_party/LLVM/`（该目录不入库，见 .gitignore 说明）
2. 构建 `CoconutMetaParser` target
3. 运行 `generate_reflection.bat`

## 相关文档

- [反射系统实现原理](反射系统实现原理.md)

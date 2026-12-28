cmake_minimum_required(VERSION 3.10)
project(CoconutRuntime)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)




#3rd party

find_package(spdlog CONFIG REQUIRED)
find_package(Vulkan REQUIRED)
find_package(glfw3 CONFIG REQUIRED)
# OpenEXR: EXR / HDR 解码 (支持全部压缩含 DWAA/DWAB)
find_package(OpenEXR CONFIG REQUIRED)

# -----------------------------------------------------------------------------
# EnTT (vendored header-only at engine/3rdparty/entt)
# -----------------------------------------------------------------------------
add_library(entt INTERFACE)
target_include_directories(entt INTERFACE ${CMAKE_SOURCE_DIR}/engine/3rdparty)


# -----------------------------------------------------------------------------
# Jolt Physics (vendored at engine/3rdparty/Jolt): 简单物理系统后端
#
# 静态库, 仅启用纯 CPU 物理核心 (不使用 Compute shader / 渲染后端)。
# 对外暴露 Jolt::Jolt, 头文件通过 <Jolt/...> 引用。
# -----------------------------------------------------------------------------
add_subdirectory(${CMAKE_SOURCE_DIR}/engine/3rdparty/Jolt ${CMAKE_BINARY_DIR}/Jolt)

# -----------------------------------------------------------------------------
# nlohmann/json (vendored header-only at engine/3rdparty/json)
#
# 用于场景/配置的文本序列化 (组件存盘、资源清单)。
# 网格/贴图数据直接从 glTF/GLB 源文件读取, 不再生成中间缓存文件。
# -----------------------------------------------------------------------------
add_library(nlohmann_json INTERFACE)
target_include_directories(nlohmann_json INTERFACE
        ${CMAKE_SOURCE_DIR}/engine/3rdparty/json/include)


# -----------------------------------------------------------------------------
# Lua 5.4 (vendored at engine/3rdparty/lua): Lua 脚本组件后端
#
# 静态库, 只编译核心库 (不含 lua.c 解释器 / luac.c 编译器)。
# 运行时通过 lua_system.cpp 的 C API 嵌入。
# -----------------------------------------------------------------------------
set(COCONUT_LUA_DIR ${CMAKE_SOURCE_DIR}/engine/3rdparty/lua)
add_library(lua STATIC
        ${COCONUT_LUA_DIR}/lapi.c
        ${COCONUT_LUA_DIR}/lauxlib.c
        ${COCONUT_LUA_DIR}/lbaselib.c
        ${COCONUT_LUA_DIR}/lcode.c
        ${COCONUT_LUA_DIR}/lcorolib.c
        ${COCONUT_LUA_DIR}/lctype.c
        ${COCONUT_LUA_DIR}/ldblib.c
        ${COCONUT_LUA_DIR}/ldebug.c
        ${COCONUT_LUA_DIR}/ldo.c
        ${COCONUT_LUA_DIR}/ldump.c
        ${COCONUT_LUA_DIR}/lfunc.c
        ${COCONUT_LUA_DIR}/lgc.c
        ${COCONUT_LUA_DIR}/linit.c
        ${COCONUT_LUA_DIR}/liolib.c
        ${COCONUT_LUA_DIR}/llex.c
        ${COCONUT_LUA_DIR}/lmathlib.c
        ${COCONUT_LUA_DIR}/lmem.c
        ${COCONUT_LUA_DIR}/loadlib.c
        ${COCONUT_LUA_DIR}/lobject.c
        ${COCONUT_LUA_DIR}/lopcodes.c
        ${COCONUT_LUA_DIR}/loslib.c
        ${COCONUT_LUA_DIR}/lparser.c
        ${COCONUT_LUA_DIR}/lstate.c
        ${COCONUT_LUA_DIR}/lstring.c
        ${COCONUT_LUA_DIR}/lstrlib.c
        ${COCONUT_LUA_DIR}/ltable.c
        ${COCONUT_LUA_DIR}/ltablib.c
        ${COCONUT_LUA_DIR}/ltm.c
        ${COCONUT_LUA_DIR}/lundump.c
        ${COCONUT_LUA_DIR}/lutf8lib.c
        ${COCONUT_LUA_DIR}/lvm.c
        ${COCONUT_LUA_DIR}/lzio.c)
target_include_directories(lua PUBLIC ${COCONUT_LUA_DIR})
if (MSVC)
    target_compile_definitions(lua PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(lua PRIVATE /W0)
else()
    target_compile_options(lua PRIVATE -w)
endif()


# -----------------------------------------------------------------------------
# ImGui (vendored docking branch, v1.93.2 WIP) + ImGuizmo
#
# docking 分支提供 ImGui::DockSpaceOverViewport / ImGuiConfigFlags_DockingEnable,
# 用于编辑器面板停靠。同时编译 GLFW / Vulkan backend。
# -----------------------------------------------------------------------------
set(IMGUI_DIR ${CMAKE_SOURCE_DIR}/engine/3rdparty/imgui-docking)
set(IMGUIZMO_DIR ${CMAKE_SOURCE_DIR}/engine/3rdparty/ImGuizmo-master/src)

add_library(imgui STATIC
        ${IMGUI_DIR}/imgui.cpp
        ${IMGUI_DIR}/imgui_draw.cpp
        ${IMGUI_DIR}/imgui_tables.cpp
        ${IMGUI_DIR}/imgui_widgets.cpp
        ${IMGUI_DIR}/imgui_demo.cpp
        ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp
        ${IMGUI_DIR}/backends/imgui_impl_vulkan.cpp
        # ImGuizmo (编辑器 gizmo 控件)
        ${IMGUIZMO_DIR}/ImGuizmo.cpp)

target_include_directories(imgui PUBLIC
        ${IMGUI_DIR}
        ${IMGUI_DIR}/backends
        ${IMGUIZMO_DIR})

target_link_libraries(imgui PUBLIC
        glfw
        Vulkan::Vulkan)





# 源文件列表
set(CCN_SOURCE_DIR
        runtime/core/log/log_system.cpp
        runtime/core/time/time_system.cpp
        runtime/core/input/input_system.cpp
        runtime/core/input/input_system.h

        # 系统文件对话框 (打开/保存文件, 零第三方依赖)
        runtime/core/base/file_dialog.h
        runtime/core/base/file_dialog.cpp

        # 反射 + 自动序列化 (meta_parser 生成代码在 _generated/)
        runtime/core/meta/json.h
        runtime/core/meta/reflection/reflection.h
        runtime/core/meta/reflection/reflection.cpp
        runtime/core/meta/reflection/reflection_register.h
        runtime/core/meta/reflection/reflection_register.cpp
        runtime/core/meta/reflection_imgui.h
        runtime/core/meta/reflection_imgui.cpp
        runtime/core/meta/serializer/serializer.h
        runtime/core/meta/serializer/serializer.cpp
        runtime/core/meta/meta_example.h
        runtime/core/meta/meta_example.cpp
        # 反射系统极简示例
        runtime/core/meta/reflection_example/player.h
        runtime/core/meta/reflection_example/reflection_example.cpp
        _generated/reflection/all_reflection.h
        _generated/serializer/all_serializer.h
        _generated/serializer/all_serializer.ipp
        runtime/core/time/time_system.h
        runtime/function/global/global_context.cpp
        runtime/function/global/global_context.h
        runtime/function/render/window_system.cpp
        runtime/function/render/window_system.h
        runtime/engine.cpp
        runtime/engine.h
        # ---- Render 模块: 入口 ----
        runtime/function/render/render_system.cpp
        runtime/function/render/render_system.h

        # ---- Render 模块: 公共类型 (common/) ----
        runtime/function/render/common/render_common.h
        runtime/function/render/common/render_type.h
        runtime/function/render/common/render_mesh.h

        # ---- Render 模块: RHI 抽象与 Vulkan 后端 (rhi/) ----
        runtime/function/render/rhi/rhi.h
        runtime/function/render/rhi/rhi_struct.h
        runtime/function/render/rhi/vulkan/vulkan_rhi.cpp
        runtime/function/render/rhi/vulkan/vulkan_rhi_context.cpp
        runtime/function/render/rhi/vulkan/vulkan_rhi_swapchain.cpp
        runtime/function/render/rhi/vulkan/vulkan_rhi_pipeline.cpp
        runtime/function/render/rhi/vulkan/vulkan_rhi_resource.cpp
        runtime/function/render/rhi/vulkan/vulkan_rhi_command.cpp
        runtime/function/render/rhi/vulkan/vulkan_rhi.h
        runtime/function/render/rhi/vulkan/vulkan_rhi_struct.h
        runtime/function/render/rhi/vulkan/vulkan_util.cpp
        runtime/function/render/rhi/vulkan/vulkan_util.h

        # ---- Render 模块: 渲染管线与 pass 基类 (pipeline/) ----
        runtime/function/render/pipeline/render_pass.cpp
        runtime/function/render/pipeline/render_pass.h
        runtime/function/render/pipeline/render_pass_base.cpp
        runtime/function/render/pipeline/render_pass_base.h
        runtime/function/render/pipeline/render_pipeline.cpp
        runtime/function/render/pipeline/render_pipeline.h
        runtime/function/render/pipeline/render_pipeline_base.cpp
        runtime/function/render/pipeline/render_pipeline_base.h

        # ---- Render 模块: 具体 pass (pass/) ----
        runtime/function/render/pass/main_camera_pass.cpp
        runtime/function/render/pass/main_camera_pass_pipeline.cpp
        runtime/function/render/pass/main_camera_pass_descriptors.cpp
        runtime/function/render/pass/main_camera_pass_draw.cpp
        runtime/function/render/pass/main_camera_pass_pipelines.cpp
        runtime/function/render/pass/main_camera_pass.h
        runtime/function/render/pass/direct_light_shadow_pass.cpp
        runtime/function/render/pass/direct_light_shadow_pass.h
        runtime/function/render/pass/ui_pass.cpp
        runtime/function/render/pass/ui/ui_internal.h
        runtime/function/render/pass/ui/ui_file_drop.cpp
        runtime/function/render/pass/ui/ui_scene_io.cpp
        runtime/function/render/pass/ui/ui_main_window.cpp
        runtime/function/render/pass/ui/ui_asset_panel.cpp
        runtime/function/render/pass/ui/ui_scene_panel.cpp
        runtime/function/render/pass/ui/ui_mesh_panel.cpp
        runtime/function/render/pass/ui/ui_physics_panel.cpp
        runtime/function/render/pass/ui/ui_skeleton_panel.cpp
        runtime/function/render/pass/ui/ui_script_panel.cpp
        runtime/function/render/pass/ui_pass.h

        # ---- Render 模块: GPU 资源 (resource/) ----
        runtime/function/render/resource/render_resource.cpp
        runtime/function/render/resource/render_resource_geometry.cpp
        runtime/function/render/resource/render_resource_texture.cpp
        runtime/function/render/resource/render_resource_material.cpp
        runtime/function/render/resource/render_resource.h
        runtime/function/render/resource/render_resource_base.cpp
        runtime/function/render/resource/render_resource_base.h
        runtime/function/render/resource/gltf_loader_internal.h
        runtime/function/render/resource/gltf_loader_utils.h
        runtime/function/render/resource/gltf_loader_materials.cpp
        runtime/function/render/resource/gltf_loader_meshes.cpp
        runtime/function/render/resource/gltf_loader_animation.cpp

        # ---- Render 模块: ECS 场景 (scene/) ----
        runtime/function/render/scene/render_scene.cpp
        runtime/function/render/scene/render_scene.h

        # 相机控制器 (function/camera/): 输入 -> 修改相机 Transform
        runtime/function/camera/camera_controller.cpp
        runtime/function/camera/camera_controller.h

        # 简单物理系统 (function/physics/): Jolt 封装 + ECS 刚体同步
        runtime/function/physics/physics_jolt_helpers.h
        runtime/function/physics/physics_system_impl.h
        runtime/function/physics/physics_system_impl.cpp
        runtime/function/physics/physics_system.cpp
        runtime/function/physics/physics_system.h

        # Lua 脚本系统 (function/script/): 执行 LuaScriptComponent
        runtime/function/script/lua_entity_api.cpp
        runtime/function/script/lua_entity_api.h
        runtime/function/script/lua_system.cpp
        runtime/function/script/lua_system.h

        # 注意: 组件定义在 resource/res_type/components/，
        #       RenderScene 在 function/render/scene/render_scene.*
        #       (旧的 function/ecs/ 目录已废弃)

        # 资源管理 (asset_manager/): glTF/GLB 导入 / 内存缓存 / 异步 / 热重载
        runtime/resource/asset_manager/asset_manager.cpp
        runtime/resource/asset_manager/asset_manager.h
        runtime/resource/asset_manager/gltf_importer.cpp
        runtime/resource/asset_manager/gltf_importer.h

        # 资源类型 (res_type/): 只保留实际使用的几何定义 + ECS 组件
        runtime/resource/res_type/types.cpp
        runtime/resource/res_type/types.h
        runtime/resource/res_type/data/basic_shape.h
        runtime/resource/res_type/components/component_common.h
        runtime/resource/res_type/components/components.h
        runtime/resource/res_type/components/name_component.h
        runtime/resource/res_type/components/transform_component.h
        runtime/resource/res_type/components/transform_component.cpp
        runtime/resource/res_type/components/render_components.h
        runtime/resource/res_type/components/camera_component.h
        runtime/resource/res_type/components/light_component.h
        runtime/resource/res_type/components/pbr_material_component.h
        runtime/resource/res_type/components/scene_order_component.h
        runtime/resource/res_type/components/static_mesh_component.h
        runtime/resource/res_type/components/texture_ref_component.h
        runtime/resource/res_type/components/reflection_test_component.h
        runtime/resource/res_type/components/rigid_body_component.h
        runtime/resource/res_type/components/skeleton_animation.cpp
        runtime/resource/res_type/components/skeleton_animation_internal.h
        runtime/resource/res_type/components/skeleton_component.h
        runtime/resource/res_type/components/skeleton_component.cpp
        runtime/resource/res_type/components/lua_script_component.h

        # 内置图元 (primitives/): Cube/Sphere/Plane/Cylinder/Capsule
        runtime/resource/primitives/primitive_mesh.cpp
        runtime/resource/primitives/primitive_mesh.h

        # 编辑器: 场景序列化 (.cscene)
        runtime/editor/scene_serializer.cpp
        runtime/editor/scene_serializer_components.cpp
        runtime/editor/scene_serializer.h
        runtime/editor/scene_serializer_internal.h
)

# 包含目录
set(CCN_INCLUDE_DIR
        ${CMAKE_SOURCE_DIR}/engine/3rdparty
        ${CMAKE_CURRENT_SOURCE_DIR}
)

# 添加静态库
add_library(CCN STATIC ${CCN_SOURCE_DIR})

# 公共包含目录
target_include_directories(CCN PUBLIC
        ${CCN_INCLUDE_DIR}
        ${Vulkan_INCLUDE_DIRS}
)

# 链接库
target_link_libraries(CCN PUBLIC
        Vulkan::Vulkan
        spdlog::spdlog
        glfw
        imgui
        entt
        nlohmann_json
        OpenEXR::OpenEXR
        Jolt::Jolt
        lua
)
target_compile_definitions(CCN
        PRIVATE
)

# Windows: 文件对话框需要 comdlg32 (GetOpenFileNameW / GetSaveFileNameW)
if (WIN32)
    target_link_libraries(CCN PUBLIC comdlg32)
endif()

# macOS
if(APPLE)
    # macOS
    target_link_libraries(CCN PUBLIC
            "-framework CoreFoundation"
            "-framework Metal"
            "-framework Cocoa"
            "-framework IOKit"
            "-framework QuartzCore"
            "-framework CoreVideo"
            "-framework IOSurface"
    )
endif()


# -----------------------------------------------------------------------------
# Shader compilation: glsl -> spv
#
# 编译产物写回 engine/shaders, 运行时通过 resolveAssetPath 查找。
# 如果机器上没有 glslc, 则直接使用仓库中已经提交的 SPIR-V。
# -----------------------------------------------------------------------------
find_program(GLSLC_EXECUTABLE
        NAMES glslc
        HINTS ENV VULKAN_SDK
        PATH_SUFFIXES Bin bin)

# CMAKE_CURRENT_SOURCE_DIR 为 engine/src, shaders 位于 engine/shaders
set(COCONUT_SHADER_DIR      ${CMAKE_CURRENT_SOURCE_DIR}/../shaders)
set(COCONUT_SHADER_GLSL_DIR ${COCONUT_SHADER_DIR}/glsl)

if(GLSLC_EXECUTABLE)
    set(COCONUT_SHADER_FILES
            mesh.vert
            mesh_gbuffer.frag
            deferred_lighting.vert
            deferred_lighting.frag
            forward_lighting.frag
            direct_light_shadow.vert
            direct_light_shadow.frag)

    set(COCONUT_SPV_FILES)

    foreach(COCONUT_SHADER ${COCONUT_SHADER_FILES})
        string(REPLACE "." "_" COCONUT_SPV_NAME ${COCONUT_SHADER})
        set(COCONUT_SPV_FILE ${COCONUT_SHADER_DIR}/${COCONUT_SPV_NAME}.spv)

        add_custom_command(
                OUTPUT  ${COCONUT_SPV_FILE}
                COMMAND ${GLSLC_EXECUTABLE} -O
                        ${COCONUT_SHADER_GLSL_DIR}/${COCONUT_SHADER}
                        -o ${COCONUT_SPV_FILE}
                DEPENDS ${COCONUT_SHADER_GLSL_DIR}/${COCONUT_SHADER}
                COMMENT "Compiling shader ${COCONUT_SHADER}"
                VERBATIM)

        list(APPEND COCONUT_SPV_FILES ${COCONUT_SPV_FILE})
    endforeach()

    add_custom_target(CCNShaders ALL DEPENDS ${COCONUT_SPV_FILES})
    add_dependencies(CCN CCNShaders)
else()
    message(WARNING "glslc not found: using the prebuilt SPIR-V files in engine/shaders")
endif()



add_subdirectory(runtime/editor)



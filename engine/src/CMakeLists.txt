cmake_minimum_required(VERSION 3.10)
project(CoconutRuntime)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)




#3rd party

find_package(spdlog CONFIG REQUIRED)
find_package(Vulkan REQUIRED)
find_package(glfw3 CONFIG REQUIRED)
# tinyexr: 源码 vendored 在 engine/3rdparty/tinyexr (单头文件 + exr_reader.hh)。
# 不用 vcpkg 的预编译 tinyexr.lib:
#   1) 它由更新的 MSVC STL 编译, 引用本工具集不存在的符号 -> LNK2019
#   2) vcpkg 的 include 里缺 exr_reader.hh, 无法源码编译
# 这里直接 include 项目内的头文件, 由 render_resource.cpp 定义 TINYEXR_IMPLEMENTATION。

# -----------------------------------------------------------------------------
# EnTT (vendored header-only at engine/3rdparty/entt)
# -----------------------------------------------------------------------------
add_library(entt INTERFACE)
target_include_directories(entt INTERFACE ${CMAKE_SOURCE_DIR}/engine/3rdparty)


# -----------------------------------------------------------------------------
# nlohmann/json (vendored header-only at engine/3rdparty/json)
#
# 用于场景/配置的文本序列化 (组件存盘、资源清单)。
# 二进制网格数据走 .casset, JSON 只存可读的元数据。
# -----------------------------------------------------------------------------
add_library(nlohmann_json INTERFACE)
target_include_directories(nlohmann_json INTERFACE
        ${CMAKE_SOURCE_DIR}/engine/3rdparty/json/include)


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
        runtime/function/render/interface/rhi.h
        runtime/function/render/interface/vulkan/vulkan_rhi.cpp
        runtime/function/render/interface/vulkan/vulkan_rhi.h
        runtime/function/render/render_system.cpp
        runtime/function/render/render_system.h
        runtime/function/render/interface/vulkan/vulkan_rhi_struct.h
        runtime/function/render/render_pass_base.cpp
        runtime/function/render/render_pass_base.h
        runtime/function/render/pass/main_camera_pass.cpp
        runtime/function/render/pass/main_camera_pass.h
        runtime/function/render/pass/ui_pass.cpp
        runtime/function/render/pass/ui_pass.h
        runtime/function/render/render_pass.cpp
        runtime/function/render/render_pass.h
        runtime/function/render/render_pipeline.cpp
        runtime/function/render/render_pipeline.h
        runtime/function/render/render_pipeline_base.cpp
        runtime/function/render/render_pipeline_base.h
        runtime/function/render/interface/rhi_struct.h
        runtime/function/render/interface/vulkan/vulkan_util.cpp
        runtime/function/render/interface/vulkan/vulkan_util.h
        runtime/function/render/render_mehs.h
        runtime/function/render/render_common.h
        runtime/function/render/render_resource_base.cpp
        runtime/function/render/render_resource_base.h
        runtime/function/render/render_type.h
        runtime/function/render/render_resource.cpp
        runtime/function/render/render_resource.h
        runtime/function/render/render_scene.cpp
        runtime/function/render/render_scene.h
        runtime/function/render/render_swap_context.cpp
        runtime/function/render/render_swap_context.h

        # 相机控制器 (function/camera/): 输入 -> 修改相机 Transform
        runtime/function/camera/camera_controller.cpp
        runtime/function/camera/camera_controller.h

        # 注意: 组件定义在 resource/res_type/components/，
        #       RenderScene 在 function/render/render_scene.*
        #       (旧的 function/ecs/ 目录已废弃)

        # 资源管理 (asset_manager/): 二进制格式 / 序列化 / 导入 / 缓存 / 异步 / 热重载
        runtime/resource/asset_manager/asset_format.h
        runtime/resource/asset_manager/asset_serializer.cpp
        runtime/resource/asset_manager/asset_serializer.h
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
        runtime/resource/res_type/components/submesh_component.h
        runtime/resource/res_type/components/texture_ref_component.h
        runtime/resource/res_type/components/texture_slot_component.h
        runtime/resource/res_type/components/reflection_test_component.h

        # 内置图元 (primitives/): Cube/Sphere/Plane/Cylinder/Capsule
        runtime/resource/primitives/primitive_mesh.cpp
        runtime/resource/primitives/primitive_mesh.h

        # 编辑器: 场景序列化 (.cscene)
        runtime/editor/scene_serializer.cpp
        runtime/editor/scene_serializer.h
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
        # vendored tinyexr (EXR/HDR 环境贴图解码)
        ${CMAKE_SOURCE_DIR}/engine/3rdparty/tinyexr
)

# 链接库
target_link_libraries(CCN PUBLIC
        Vulkan::Vulkan
        spdlog::spdlog
        glfw
        imgui
        entt
        nlohmann_json
)
target_compile_definitions(CCN
        PRIVATE
)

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
            forward_lighting.frag)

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

# -----------------------------------------------------------------------------
# 运行时资源复制到构建目录
#
# 把 engine/assert (模型/贴图/.casset/场景) 与 engine/shaders (SPIR-V)
# 整体复制到 ${CMAKE_BINARY_DIR}, 这样运行时统一使用相对路径:
#   assert/xxx.gltf  /  shaders/xxx.spv  /  assert/scene.cscene
# 不再依赖 CWD 或 resolveAssetPath 的向上查找。
# -----------------------------------------------------------------------------
add_custom_target(CCNCopyAssets ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_SOURCE_DIR}/engine/assert" "${CMAKE_BINARY_DIR}/assert"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_SOURCE_DIR}/engine/shaders" "${CMAKE_BINARY_DIR}/shaders"
        COMMENT "Copying runtime assets (assert/, shaders/) to build directory"
)

add_dependencies(CCN CCNCopyAssets)


add_subdirectory(runtime/editor)



# -----------------------------------------------------------------------------
# Jolt Physics (vendored at engine/3rdparty/Jolt)
#
# 以静态库方式构建, 只使用 CPU 物理模拟:
#   - 不启用 DX12 / Vulkan / Metal / WebGPU / CPU compute (无 Compute shader)
#   - 不启用 ObjectStream / 调试渲染器 / 性能剖析
# 对外暴露 Jolt::Jolt 目标, 头文件根目录为 engine/3rdparty (即 <Jolt/...>)。
# -----------------------------------------------------------------------------
cmake_minimum_required(VERSION 3.20)
project(JoltPhysics LANGUAGES CXX)

# Jolt.cmake 约定 JOLT_PHYSICS_ROOT = ${PHYSICS_REPO_ROOT}/Jolt
set(PHYSICS_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")

# 构建选项 (全部关闭, 仅保留纯 CPU 核心物理)
set(JPH_BUILD_SHARED_LIBS            OFF CACHE BOOL "" FORCE)
set(ENABLE_OBJECT_STREAM             OFF CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DISTRIBUTION   OFF CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(PROFILER_IN_DISTRIBUTION         OFF CACHE BOOL "" FORCE)
set(PROFILER_IN_DEBUG_AND_RELEASE    OFF CACHE BOOL "" FORCE)
set(JPH_USE_EXTERNAL_PROFILE         OFF CACHE BOOL "" FORCE)
set(JPH_USE_DX12                     OFF CACHE BOOL "" FORCE)
set(JPH_USE_VK                       OFF CACHE BOOL "" FORCE)
set(JPH_USE_MTL                      OFF CACHE BOOL "" FORCE)
set(JPH_USE_WGPU                     OFF CACHE BOOL "" FORCE)
set(JPH_USE_CPU_COMPUTE              OFF CACHE BOOL "" FORCE)
set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF CACHE BOOL "" FORCE)
set(DISABLE_CUSTOM_ALLOCATOR         OFF CACHE BOOL "" FORCE)
set(USE_ASSERTS                      OFF CACHE BOOL "" FORCE)
set(DOUBLE_PRECISION                 OFF CACHE BOOL "" FORCE)
set(CROSS_PLATFORM_DETERMINISTIC     OFF CACHE BOOL "" FORCE)
set(USE_VSX                          OFF CACHE BOOL "" FORCE)

# 指令集: 保持编译器默认 (x64 下 Jolt 自动使用 SSE2), 不做跨平台下载/编译
set(USE_AVX512                       OFF CACHE BOOL "" FORCE)
set(USE_AVX2                         OFF CACHE BOOL "" FORCE)
set(USE_AVX                          OFF CACHE BOOL "" FORCE)
set(USE_SSE4_1                       OFF CACHE BOOL "" FORCE)
set(USE_SSE4_2                       OFF CACHE BOOL "" FORCE)
set(USE_LZCNT                        OFF CACHE BOOL "" FORCE)
set(USE_TZCNT                        OFF CACHE BOOL "" FORCE)
set(USE_F16C                         OFF CACHE BOOL "" FORCE)
set(USE_FMADD                        OFF CACHE BOOL "" FORCE)

include("${CMAKE_CURRENT_SOURCE_DIR}/Jolt.cmake")

# CMake 4.0 会把 C++ 标准标志以 "-" 前缀 (-std:c++17) 传给 MSVC,
# 而 cl.exe 只接受 "/std:c++17", 导致 CLion 编译探测失败。
# 保持 3.x 可避免此问题。
cmake_minimum_required(VERSION 3.20)
project(CoconutEngine)

set(CMAKE_CXX_STANDARD 17)

set(ENGINE_ROOT_DIR ${CMAKE_SOURCE_DIR})

# -----------------------------------------------------------------------------
# meta_parser: C++ 反射代码生成工具 (基于 libclang)
#
# 解析带 REFLECTION_TYPE / CLASS / META 注解的头文件, 生成:
#   engine/src/_generated/reflection/*.h
#   engine/src/_generated/serializer/*.h / *.ipp
#
# 生成物是构建产物, 由 CCN target 的预构建步骤自动生成。
# -----------------------------------------------------------------------------
set(META_PARSER_DIR ${CMAKE_SOURCE_DIR}/engine/src/meta_parser)
add_subdirectory(engine/src/meta_parser)

add_subdirectory(engine/src)

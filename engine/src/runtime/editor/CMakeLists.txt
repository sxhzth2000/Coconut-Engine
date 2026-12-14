add_executable(CoconutEngine
        main.cpp
)

target_link_libraries(CoconutEngine PRIVATE
        CCN
)

# Release: 使用 Windows GUI 子系统, 不创建控制台窗口
# Debug  : 保持控制台子系统, 方便看日志
set_target_properties(CoconutEngine PROPERTIES
        WIN32_EXECUTABLE "$<IF:$<CONFIG:Release>,ON,OFF>"
        VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/engine")

# 入口点必须与子系统保持一致: Release 用 WinMain, 其余配置用 main
target_compile_definitions(CoconutEngine PRIVATE
        $<$<CONFIG:Release>:COCONUT_GUI_APP>)

# 把 shader 复制到可执行文件目录, 这样从 build 目录启动也能找到资源。
#
# 注意: POST_BUILD 只在这个目标重新链接时才会执行。如果只改了 .glsl / .spv
# 而 C++ 没变, shader 就不会被复制, 运行时就还在用输出目录里的旧 SPIR-V
# (曾经导致"改了 shader 但画面没变化")。
# 因此这里把 shader 文件声明成 CoconutEngine 的显式依赖, 保证它一改就重新链接,
# 从而触发下面的复制步骤。
file(GLOB COCONUT_SHADER_OUTPUTS CONFIGURE_DEPENDS
        ${CMAKE_SOURCE_DIR}/engine/shaders/*.spv
        ${CMAKE_SOURCE_DIR}/engine/shaders/glsl/*)

set_property(TARGET CoconutEngine APPEND PROPERTY OBJECT_DEPENDS ${COCONUT_SHADER_OUTPUTS})

add_custom_command(TARGET CoconutEngine POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                ${CMAKE_SOURCE_DIR}/engine/shaders
                $<TARGET_FILE_DIR:CoconutEngine>/shaders
        COMMENT "Copying shaders to the output directory")

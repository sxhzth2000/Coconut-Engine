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
# 之前用 POST_BUILD 拷贝 + OBJECT_DEPENDS 强制重链接: 在 Ninja 生成器下
# OBJECT_DEPENDS 对"只改了 .glsl/.spv 而 C++ 没变"的情况不会触发 CoconutEngine
# 重链接, POST_BUILD 不执行 -> 输出目录里还是旧 SPIR-V (改了 shader 画面没变化)。
# 改成独立的 ALL 目标, 每次构建都同步一遍 (copy_directory 内容相同会跳过, 开销极小),
# 并且依赖 CCNShaders, 保证先编译 glsl -> spv 再拷贝。
add_custom_target(CCNShadersToExe ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                ${CMAKE_SOURCE_DIR}/engine/shaders
                $<TARGET_FILE_DIR:CoconutEngine>/shaders
        COMMENT "Copying shaders to the output directory")
add_dependencies(CCNShadersToExe CCNShaders)
add_dependencies(CoconutEngine CCNShadersToExe)

# 把 assert (模型/贴图/环境贴图) 复制到 exe 同目录:
# 运行时工作目录是 exe 所在目录, "assert/xxx" 和场景存档 "assert/scene.cscene"
# 都从这里解析, 这样 exe 目录自包含, 不依赖 cwd 向上查找。
# 用 ALL 自定义目标而不是 POST_BUILD: 只改/新增资源、不重新链接 exe 时也要能同步过去。
# 同步逻辑在 sync_assets_to_exe.cmake: *.cscene 是运行时在 exe 目录保存的场景,
# 从源目录同步时不允许覆盖它。
add_custom_target(CCNAssetsToExe ALL
        COMMAND ${CMAKE_COMMAND}
                "-DSRC=${CMAKE_SOURCE_DIR}/engine/assert"
                "-DDST=$<TARGET_FILE_DIR:CoconutEngine>/assert"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/sync_assets_to_exe.cmake"
        COMMENT "Copying assets (assert/) to the executable directory")
add_dependencies(CoconutEngine CCNAssetsToExe)

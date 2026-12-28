# 构建期脚本 (cmake -P): 把 engine/assert 同步到 exe 同目录的 assert/。
#
# 参数: -DSRC=<engine/assert> -DDST=<exe 目录>/assert
#
# 规则:
#   - *.cscene 是运行时在 exe 目录保存的场景存档, 不能被源目录覆盖, 跳过。
#   - 其余文件用 copy_if_different, 没变化时不重写, 构建更快。
#   - glTF/GLB 直接由运行时解析, 不再生成/同步任何导入缓存 (.casset)。

if(NOT DEFINED SRC OR NOT DEFINED DST)
    message(FATAL_ERROR "sync_assets_to_exe.cmake requires -DSRC=<dir> and -DDST=<dir>")
endif()

if(NOT IS_DIRECTORY "${SRC}")
    message(FATAL_ERROR "sync_assets_to_exe.cmake: source dir not found: ${SRC}")
endif()

file(MAKE_DIRECTORY "${DST}")

file(GLOB_RECURSE asset_files RELATIVE "${SRC}" "${SRC}/*")

foreach(rel IN LISTS asset_files)
    set(src_file "${SRC}/${rel}")
    set(dst_file "${DST}/${rel}")

    if(rel MATCHES "\\.cscene$")
        # 场景存档归 exe 目录所有: 目标已存在时永不覆盖运行时存档;
        # 仅当 exe 目录还没有同名场景时, 才把源目录里的场景作为初始默认场景复制过去
        # (否则全新构建目录启动后会是一个空场景)。
        if(EXISTS "${dst_file}")
            continue()
        endif()
    endif()

    get_filename_component(dst_dir "${dst_file}" DIRECTORY)

    execute_process(COMMAND "${CMAKE_COMMAND}" -E make_directory "${dst_dir}"
            RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "sync_assets_to_exe.cmake: make_directory failed: ${dst_dir}")
    endif()

    execute_process(COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${src_file}" "${dst_file}"
            RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR
                "sync_assets_to_exe.cmake: copy failed: ${src_file} -> ${dst_file}")
    endif()
endforeach()

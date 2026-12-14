//
// 资源路径解析
//
// 运行时资源由 CMake 复制到构建目录, 代码统一使用相对路径:
//   assert/xxx.gltf   shaders/xxx.spv   assert/scene.cscene
//
// 从构建目录启动时这些相对路径直接可用。
// 保留向上查找作为兼容 (直接从源码目录/IDE 启动时仍能找到 engine/ 下的资源)。
//

#pragma once

#include <filesystem>
#include <string>
#include <system_error>

namespace Coconut {

    inline std::string resolveAssetPath(const std::string& relative_path)
    {
        namespace fs = std::filesystem;

        std::error_code ec;

        // 1. 当前工作目录 (构建目录, CMake 已把 assert/shaders 复制过来)
        //    这是运行时最优先的位置。
        if (fs::exists(relative_path, ec)) {
            return relative_path;
        }

        // 2. 从当前工作目录逐级向上查找, 兼容直接从源码目录启动的情况
        fs::path directory = fs::current_path(ec);
        for (int level = 0; level < 8 && !directory.empty(); ++level) {
            const fs::path candidates[] = {
                directory / relative_path,
                directory / "engine" / relative_path,
            };

            for (const auto& candidate : candidates) {
                if (fs::exists(candidate, ec)) {
                    return candidate.string();
                }
            }

            if (!directory.has_parent_path()) {
                break;
            }
            directory = directory.parent_path();
        }

        // 3. 找不到时原样返回 (保存新文件等场景会自己创建目录)
        return relative_path;
    }

}  // namespace Coconut

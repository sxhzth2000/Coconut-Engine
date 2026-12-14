//
// 场景环境设置 (随 .cscene 持久化)
//
// 目前只包含 IBL 环境贴图相关参数, 放在场景文件里而不是全局配置:
// 每个场景可以有自己的环境光。
//
#pragma once

#include <string>

namespace Coconut {

    struct SceneEnvironmentSettings {
        // 环境贴图路径 (equirectangular HDR, 如 .exr)。
        // 空表示不加载环境贴图 (退化为常数环境光)。
        std::string environment_map_path;

        // 环境光强度 (乘到 IBL 采样结果上)
        float environment_intensity{1.0f};

        // 是否使用环境贴图
        bool enabled{true};
    };

}  // namespace Coconut

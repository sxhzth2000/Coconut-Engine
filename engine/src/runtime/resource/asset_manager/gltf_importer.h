//
// GltfImporter: glTF/GLB -> SceneData (CPU 端中间表示)
//
// 从原 RenderResourceBase::loadScene 抽出, 独立成资源层模块,
// 这样 ResourceManager 可以在没有 RHI 的情况下做导入 (纯 CPU)。
//

#pragma once

#include <string>

#include "runtime/function/render/common/render_type.h"

namespace Coconut {

    class GltfImporter {
    public:
        // 解析 glTF / GLB, 输出完整的 SceneData
        // (网格 / 材质 / 贴图 / 节点 / 动画 / 骨骼)
        // 返回 false 时 out_error 带原因。
        static bool import(const std::string& path,
                           SceneData& out_scene,
                           std::string* out_error = nullptr);
    };

}  // namespace Coconut



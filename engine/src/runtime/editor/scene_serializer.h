//
// SceneSerializer: ECS 场景的 JSON 序列化
//
// 分工:
//   - 网格/贴图等大块二进制数据 -> .casset (AssetSerializer)
//   - 场景结构/组件参数等可读数据 -> .cscene (JSON, 本文件)
//
// .cscene 只引用 .casset 的路径 + 实体的组件参数,
// 因此改材质参数、挪物体位置不需要重导模型。
//

#pragma once

#include <string>

#include "runtime/editor/scene_environment.h"
#include "runtime/function/render/render_scene.h"

namespace Coconut {

    class SceneSerializer {
    public:
        // 保存 ECS 世界到 JSON
        //   asset_reference: 场景引用的 .casset 路径 (可为空)
        //   environment    : 场景环境设置 (IBL 环境贴图等); 为 null 时不写入
        static bool save(const RenderScene& scene,
                         const std::string& output_path,
                         const std::string& asset_reference = {},
                         const SceneEnvironmentSettings* environment = nullptr);

        // 从 JSON 加载到 ECS 世界 (会先清空)
        //   out_environment: 可选, 返回 JSON 里保存的环境设置 (没有则保持默认)
        static bool load(const std::string& input_path,
                         RenderScene& out_scene,
                         std::string* out_asset_reference = nullptr,
                         std::string* out_error = nullptr,
                         SceneEnvironmentSettings* out_environment = nullptr);

        // 只读取 JSON 里的资源引用, 不构建实体 (用于先加载 .casset)
        static bool readAssetReference(const std::string& input_path,
                                       std::string& out_asset_reference);
    };

}  // namespace Coconut


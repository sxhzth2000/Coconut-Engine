//
// SceneSerializer: ECS 场景的 JSON 序列化
//
// 分工:
//   - 网格/贴图等大块数据 -> 直接读取 glTF/GLB 源文件 (GltfImporter)
//   - 场景结构/组件参数等可读数据 -> .cscene (JSON, 本文件)
//
// .cscene 只引用 glTF/GLB 源文件路径 + 实体的组件参数,
// 因此改材质参数、挪物体位置不需要重导模型。
//

#pragma once

#include <string>

#include "runtime/editor/scene_environment.h"
#include "runtime/function/render/scene/render_scene.h"

namespace Coconut {

    class SceneSerializer {
    public:
        // 保存 ECS 世界到 JSON
        //   environment: 场景环境设置 (IBL 环境贴图等); 为 null 时不写入
        static bool save(const RenderScene& scene,
                         const std::string& output_path,
                         const SceneEnvironmentSettings* environment = nullptr);

        // 从 JSON 加载到 ECS 世界 (会先清空)
        //   out_environment: 可选, 返回 JSON 里保存的环境设置 (没有则保持默认)
        static bool load(const std::string& input_path,
                         RenderScene& out_scene,
                         std::string* out_error = nullptr,
                         SceneEnvironmentSettings* out_environment = nullptr);
    };

}  // namespace Coconut


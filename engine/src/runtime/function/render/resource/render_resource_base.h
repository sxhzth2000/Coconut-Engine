//
// render_resource_base.h (精简版)
#pragma once

#include <memory>
#include <string>

#include "runtime/function/render/common/render_type.h"

namespace Coconut {
    // 资源加载器基类: 只负责把磁盘上的 glTF / 贴图解析成 CPU 端数据,
    // GPU 资源由 RenderResource 负责创建。
    class RenderResourceBase {
    public:
        virtual ~RenderResourceBase();

        // 加载整个 glTF 场景 (网格 + 材质 + 贴图 + 节点变换)
        virtual SceneData loadScene(std::string filename);

        // 加载静态网格（从 glTF 文件, 会把场景中所有网格合并成一个）
        virtual StaticMeshData loadStaticMesh(std::string filename);

        // 加载纹理
        virtual std::shared_ptr<TextureData> loadTexture(std::string filename);
    };
}

//
// GltfImporter 实现
//
// 复用 RenderResourceBase::loadScene 的解析逻辑, 但不依赖 RHI。
//

#include "gltf_importer.h"

#include "runtime/core/base/asset_path.h"
#include "runtime/core/base/macro.h"
#include "runtime/function/render/resource/render_resource_base.h"

namespace Coconut {

    bool GltfImporter::import(const std::string& path, SceneData& out_scene,
                              std::string* out_error) {
        const std::string resolved = resolveAssetPath(path);

        RenderResourceBase loader;
        SceneData          scene = loader.loadScene(resolved);

        // loadScene 在失败时返回空场景 (meshes 为空)
        if (scene.meshes.empty()) {
            if (out_error) {
                *out_error = "glTF parse produced no meshes (可能文件不存在或格式损坏): " + path;
            }
            LOG_ERROR("GltfImporter::import failed: {}", path);
            return false;
        }

        out_scene = std::move(scene);
        return true;
    }

}  // namespace Coconut


//
// gltf_loader_internal.h: glTF 加载各阶段的内部接口
//
// loadScene 只负责加载文件并编排下列阶段:
//   loadGltfMaterials -> loadGltfMeshes -> loadGltfAnimations -> loadGltfSkins
//

#pragma once

#include <filesystem>
#include <string>

#include <tiny_gltf.h>

#include "runtime/function/render/common/render_type.h"

namespace Coconut {
    namespace gltf_loader {

        void loadGltfMaterials(const tinygltf::Model& model, SceneData& scene,
                               const std::filesystem::path& gltf_directory);

        void loadGltfMeshes(const tinygltf::Model& model, SceneData& scene,
                            const std::string& resolved_path);

        void loadGltfAnimations(const tinygltf::Model& model, SceneData& scene);

        void loadGltfSkins(const tinygltf::Model& model, SceneData& scene);

    }  // namespace gltf_loader
}  // namespace Coconut

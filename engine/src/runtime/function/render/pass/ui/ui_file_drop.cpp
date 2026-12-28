//
// UIPass: 窗口拖放分流 + 路径工具
//

#include "runtime/function/render/pass/ui_pass.h"

#include <cctype>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "runtime/core/base/macro.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/resource/render_resource.h"
#include "runtime/function/render/scene/render_scene.h"
#include "runtime/function/render/window_system.h"

namespace Coconut {

    std::string UIPass::toProjectRelative(const std::string& absolute_path) const {
        namespace fs = std::filesystem;

        if (absolute_path.empty()) {
            return absolute_path;
        }

        fs::path p(absolute_path);
        if (!p.is_absolute()) {
            return absolute_path;
        }

        std::error_code ec;
        const fs::path cwd = fs::current_path(ec);

        // 优先转成相对当前工作目录 (构建目录), 场景/资源都用相对路径
        const fs::path rel_cwd = fs::relative(p, cwd, ec);
        if (!ec && !rel_cwd.empty() && rel_cwd.string().rfind("..", 0) != 0) {
            return rel_cwd.generic_string();
        }

        // 回退: 向上找 "assert" 目录的父目录作为工程根
        for (fs::path dir = cwd; !dir.empty(); dir = dir.parent_path()) {
            const fs::path assert_dir = dir / "assert";
            if (fs::exists(assert_dir, ec)) {
                const fs::path rel = fs::relative(p, dir, ec);
                if (!ec && rel.string().rfind("..", 0) != 0) {
                    return rel.generic_string();
                }
                break;
            }
            if (!dir.has_parent_path()) {
                break;
            }
        }

        // 无法相对化: 原样返回绝对路径 (也能用, 只是不便携带)
        return p.generic_string();
    }


    std::string UIPass::toLowerExtension(const std::string& path) const {
        const size_t dot = path.find_last_of('.');
        if (dot == std::string::npos) {
            return std::string{};
        }
        std::string ext = path.substr(dot);
        for (char& c : ext) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return ext;
    }


    // -------------------------------------------------------------------------
    // 拖放进窗口的文件按扩展名分流:
    //   .gltf/.glb  -> 加载模型 (追加实体)
    //   .exr/.hdr   -> 换环境贴图 (IBL)
    //   .cscene     -> 加载场景
    //   图片        -> 换到选中实体第一个 submesh 的 base color 槽
    // -------------------------------------------------------------------------
    void UIPass::handleDroppedFiles() {
        if (!m_render_scene || !m_render_resource) {
            return;
        }

        auto window_system = g_runtime_global_context.m_window_system;
        if (!window_system) {
            return;
        }

        const std::vector<std::string> dropped = window_system->consumeDroppedFiles();
        for (const std::string& raw : dropped) {
            if (raw.empty()) {
                continue;
            }

            const std::string path = toProjectRelative(raw);
            const std::string ext  = toLowerExtension(path);

            if (ext == ".gltf" || ext == ".glb") {
                loadModel(path);
            } else if (ext == ".exr" || ext == ".hdr") {
                setEnvironmentMap(path);
            } else if (ext == ".cscene") {
                // 场景加载会清空 registry; buildUI 最先调用本函数, 此时未开始遍历实体, 安全
                loadSceneFromPath(path);
            } else if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" ||
                       ext == ".tga" || ext == ".bmp") {
                // 图片: 换到选中实体第一个 submesh 的 Base Color 槽
                auto& registry = m_render_scene->registry();
                SubMesh* target = nullptr;
                if (m_selected_entity == entt::null || !registry.valid(m_selected_entity)) {
                    m_scene_status = "Drop image: select an entity first";
                } else if (auto* sm = registry.try_get<StaticMeshComponent>(m_selected_entity);
                           sm != nullptr && !sm->submeshes.empty()) {
                    target = &sm->submeshes[0];
                } else {
                    m_scene_status = "Drop image: selected entity has no mesh";
                }

                if (target != nullptr) {
                    target->material.base_color_texture = path;
                    if (target->material.material_index >= 0 && m_render_resource != nullptr) {
                        // 材质被同模型的多个实例共享时, 先分离出独占副本再换贴图
                        target->material.material_index =
                            m_render_resource->detachMaterialIfShared(
                                target->material.material_index);
                    }
                    if (target->material.material_index >= 0 &&
                        m_render_resource->setMaterialTexture(target->material.material_index,
                                                              0, path)) {
                        m_scene_status = "Base color: " + path;
                    } else {
                        m_scene_status = "Failed to set base color texture: " + path;
                    }
                }
                LOG_INFO("drop: image '{}'", path);
            } else {
                m_scene_status = "Unsupported file type: " + path;
                LOG_WARN("drop: unsupported file '{}'", path);
            }
        }
    }

}  // namespace Coconut

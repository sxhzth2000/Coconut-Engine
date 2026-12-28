//
// UIPass: 窗口文件拖放分流
//

#include "runtime/function/render/pass/ui_pass.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_vulkan.h>

#include "runtime/core/base/file_dialog.h"
#include "runtime/core/base/macro.h"
#include "runtime/core/meta/reflection_imgui.h"
#include "runtime/editor/scene_serializer.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/physics/physics_system.h"
#include "runtime/function/render/resource/render_resource.h"
#include "runtime/function/render/rhi/vulkan/vulkan_rhi.h"
#include "runtime/function/render/scene/render_scene.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/resource/primitives/primitive_mesh.h"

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

        // 回退: 相对 "engine/assert" 的祖先目录, 即向上找 assert 的位置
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

            // ---- 按扩展名分流 ----
            if (ext == ".gltf" || ext == ".glb") {
                // 模型: 加载并追加到场景
                loadModel(path);
                LOG_INFO("drop: loaded model '{}'", path);
            } else if (ext == ".exr" || ext == ".hdr") {
                // HDR 环境贴图
                if (m_render_resource->loadEnvironmentMap(path)) {
                    std::snprintf(m_env_map_path, sizeof(m_env_map_path), "%s", path.c_str());
                    m_scene_status = "Env map: " + path;
                }
                LOG_INFO("drop: env map '{}'", path);
            } else if (ext == ".cscene") {
                // 场景: 覆盖路径并加载。
                // 注意: buildUI 开头调用本函数, 此时尚未开始遍历实体, clear registry 安全。
                std::snprintf(m_scene_path, sizeof(m_scene_path), "%s", path.c_str());
                std::string error;
                SceneEnvironmentSettings env;
                if (SceneSerializer::load(path, *m_render_scene, &error, &env)) {
                    m_render_resource->requestGeometryRebuild();
                    m_render_scene->ensureSceneEntities();

                    // 恢复环境贴图 (贴图槽已并入 rebuildGeometryFromRecipes 末尾)
                    if (env.enabled && !env.environment_map_path.empty()) {
                        m_render_resource->loadEnvironmentMap(env.environment_map_path);
                        m_render_resource->setEnvironmentIntensity(env.environment_intensity);
                        std::snprintf(m_env_map_path, sizeof(m_env_map_path), "%s",
                                      env.environment_map_path.c_str());
                    }

                    m_selected_entity = entt::null;
                    m_scene_status = "Loaded (drop): " + path;
                } else {
                    m_scene_status = "Load failed (drop): " + error;
                }
                LOG_INFO("drop: scene '{}' loaded={}", path, error.empty());
            } else if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" ||
                       ext == ".tga" || ext == ".bmp") {
                // 图片: 若当前选中实体有 StaticMesh, 换到它的第一个 submesh Base Color 槽
                if (m_selected_entity != entt::null) {
                    auto& registry = m_render_scene->registry();
                    if (auto* sm = registry.try_get<StaticMeshComponent>(m_selected_entity)) {
                        if (!sm->submeshes.empty()) {
                            SubMesh& sub = sm->submeshes[0];
                            sub.material.base_color_texture = path;

                            if (sub.material.material_index >= 0 &&
                                m_render_resource->setMaterialTexture(sub.material.material_index,
                                                                      0, path)) {
                                m_scene_status = "Base color -> " + path;
                            } else {
                                m_scene_status = "换纹理失败: " + path;
                            }
                        } else {
                            m_scene_status = "拖放图片: 选中实体没有子网格";
                        }
                    } else {
                        m_scene_status = "拖放图片: 选中实体没有 StaticMesh";
                    }
                } else {
                    m_scene_status = "拖放图片: 请先在场景中选中一个实体";
                }
                LOG_INFO("drop: image '{}'", path);
            } else {
                m_scene_status = "不支持的文件类型: " + path;
                LOG_WARN("drop: unsupported file '{}'", path);
            }
        }
    }

}  // namespace Coconut

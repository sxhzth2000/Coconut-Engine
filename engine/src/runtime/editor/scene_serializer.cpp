//
// SceneSerializer 实现 (nlohmann/json)
//

#include "scene_serializer.h"
#include "runtime/editor/scene_serializer_internal.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <vector>

#include <nlohmann/json.hpp>

#include "runtime/core/base/macro.h"
#include "runtime/resource/res_type/components/components.h"

namespace Coconut {
    namespace scene_detail {


        // 场景路径直接用相对路径 (assert/scene.cscene)。
        // CMake 已把 engine/assert 复制到构建目录, 运行时工作目录即构建目录,
        // 所以 "assert/scene.cscene" 直接可用。
        // 加载已存在的文件时若当前目录没有, 再回退到 engine/ 前缀 (兼容源码目录启动)。
        std::filesystem::path resolveScenePath(const std::string& path) {
            namespace fs = std::filesystem;
            std::error_code ec;

            fs::path p(path);
            if (p.is_absolute()) {
                return p;
            }

            // 1. 构建目录中的相对路径 (首选)
            if (fs::exists(p, ec)) {
                return p;
            }

            // 2. 兼容: 从源码目录启动时资源在 engine/ 下
            fs::path engine_path = fs::path("engine") / p;
            if (fs::exists(engine_path, ec)) {
                return engine_path;
            }

            // 3. 都不存在 (保存新文件) -> 返回原相对路径, 由调用方创建父目录
            return p;
        }

    }  // namespace scene_detail

    using namespace scene_detail;

    bool SceneSerializer::save(const RenderScene& scene, const std::string& output_path,
                               const SceneEnvironmentSettings* environment) {
        json root;
        root["version"]      = k_scene_version;
        root["entity_count"] = scene.entityCount();

        // 环境设置 (IBL 环境贴图等)
        if (environment) {
            root["environment"] = {
                {"map_path", environment->environment_map_path},
                {"intensity", environment->environment_intensity},
                {"enabled", environment->enabled},
            };
        }

        const auto& registry = scene.registry();
        json        entities = json::array();

        // 遍历所有带 Name 的实体。
        // 按 sort_order 排序后写入, 保证保存顺序 == 实际绘制顺序。
        auto view = registry.view<const NameComponent>();
        std::vector<entt::entity> sorted_entities;
        for (auto [entity, name] : view.each()) {
            (void)name;
            sorted_entities.push_back(entity);
        }
        std::sort(sorted_entities.begin(), sorted_entities.end(),
                  [&](entt::entity a, entt::entity b) {
                      uint32_t oa = static_cast<uint32_t>(a);
                      uint32_t ob = static_cast<uint32_t>(b);
                      if (const auto* ca = registry.try_get<SceneOrderComponent>(a)) oa = ca->order;
                      if (const auto* cb = registry.try_get<SceneOrderComponent>(b)) ob = cb->order;
                      return oa < ob;
                  });

        uint32_t save_order = 0;
        for (entt::entity entity : sorted_entities) {
            const auto& name = registry.get<const NameComponent>(entity);
            json entity_json;
            entity_json["id"]    = static_cast<uint32_t>(entity);
            entity_json["name"]  = name.name;
            entity_json["order"] = save_order++;

            json components = json::object();

            writeComponents(scene, entity, components);
            entity_json["components"] = components;
            entities.push_back(entity_json);
        }

        root["entities"] = entities;

        const auto resolved_path = resolveScenePath(output_path);

        // 确保父目录存在 (新文件场景)
        std::error_code ec;
        std::filesystem::create_directories(resolved_path.parent_path(), ec);

        std::ofstream file(resolved_path);
        if (!file.is_open()) {
            LOG_ERROR("SceneSerializer::save: cannot open '{}' (resolved: {})",
                      output_path, resolved_path.string());
            return false;
        }

        file << root.dump(2);
        file.close();

        LOG_INFO("SceneSerializer: saved '{}' ({} entities)", output_path, entities.size());
        return true;
    }

    bool SceneSerializer::load(const std::string& input_path, RenderScene& out_scene,
                               std::string* out_error,
                               SceneEnvironmentSettings* out_environment) {
        std::ifstream file(resolveScenePath(input_path));
        if (!file.is_open()) {
            if (out_error) {
                *out_error = "cannot open scene file: " + input_path;
            }
            return false;
        }

        json root;
        try {
            file >> root;
        } catch (const json::exception& err) {
            if (out_error) {
                *out_error = std::string("json parse error: ") + err.what();
            }
            return false;
        }
        file.close();

        // 环境设置 (IBL 环境贴图等)
        if (out_environment) {
            if (root.contains("environment") && root["environment"].is_object()) {
                const json& env = root["environment"];
                out_environment->environment_map_path =
                    env.value("map_path", std::string{});
                out_environment->environment_intensity =
                    env.value("intensity", 1.0f);
                out_environment->enabled = env.value("enabled", true);
            } else {
                *out_environment = SceneEnvironmentSettings{};
            }
        }

        out_scene.clear();
        auto& registry = out_scene.registry();

        const json& entities = root.contains("entities") ? root["entities"] : json::array();

        for (const json& entity_json : entities) {
            const entt::entity entity = registry.create();

            // Name
            // 注意: 必须走 makeUniqueName, 与 createEntity() 保持一致。
            // 直接 emplace 保存的名字会绕过去重, 导致反序列化后重名。
            NameComponent name;
            name.name = out_scene.makeUniqueName(
                entity_json.value("name", std::string{"Entity"}));
            registry.emplace<NameComponent>(entity, name);

            // 显式绘制顺序 (保证反序列化后与保存时一致)
            SceneOrderComponent order;
            order.order = entity_json.value("order", static_cast<uint32_t>(entity));
            registry.emplace<SceneOrderComponent>(entity, order);

            if (!entity_json.contains("components")) {
                continue;
            }

            const json& components = entity_json["components"];

            readComponents(components, out_scene, entity);
            // 世界变换 (加载后由 updateWorldTransforms 重算, 这里先占位)
            registry.emplace<WorldTransformComponent>(entity);
            registry.emplace<HierarchyComponent>(entity);
        }

        // 恢复场景级实体句柄 (从组件反查)
        {
            auto camera_view = registry.view<CameraComponent>();
            if (!camera_view.empty()) {
                out_scene.setCameraEntity(*camera_view.begin());
            }

            auto light_view = registry.view<LightComponent>();
            for (auto entity : light_view) {
                const auto& light = light_view.get<LightComponent>(entity);
                if (light.type == LightType::Directional) {
                    out_scene.setDirectionalLightEntity(entity);
                } else {
                    out_scene.setPointLightEntity(entity);
                }
            }

            auto ambient_view = registry.view<AmbientLightComponent>();
            if (!ambient_view.empty()) {
                out_scene.setAmbientLightEntity(*ambient_view.begin());
            }
        }

        LOG_INFO("SceneSerializer: loaded '{}' ({} entities)", input_path, entities.size());
        return true;
    }

}  // namespace Coconut


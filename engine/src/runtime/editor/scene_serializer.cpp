//
// SceneSerializer 实现 (nlohmann/json)
//

#include "scene_serializer.h"

#include <filesystem>
#include <fstream>

#include <nlohmann/json.hpp>

#include "runtime/core/base/macro.h"
#include "runtime/resource/res_type/components/components.h"

namespace Coconut {

    namespace {

        using json = nlohmann::json;

        constexpr const char* k_scene_version = "1.0";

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

        // ---- glm <-> json ----
        json vec3ToJson(const glm::vec3& v) {
            return json::array({v.x, v.y, v.z});
        }

        glm::vec3 jsonToVec3(const json& j, const glm::vec3& fallback = glm::vec3(0.0f)) {
            if (!j.is_array() || j.size() < 3) {
                return fallback;
            }
            return glm::vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
        }

        json vec4ToJson(const glm::vec4& v) {
            return json::array({v.x, v.y, v.z, v.w});
        }

        glm::vec4 jsonToVec4(const json& j, const glm::vec4& fallback = glm::vec4(1.0f)) {
            if (!j.is_array() || j.size() < 4) {
                return fallback;
            }
            return glm::vec4(j[0].get<float>(), j[1].get<float>(), j[2].get<float>(),
                             j[3].get<float>());
        }

        json mat4ToJson(const glm::mat4& m) {
            json array = json::array();
            for (int col = 0; col < 4; ++col) {
                for (int row = 0; row < 4; ++row) {
                    array.push_back(m[col][row]);
                }
            }
            return array;
        }

        glm::mat4 jsonToMat4(const json& j) {
            glm::mat4 m(1.0f);
            if (!j.is_array() || j.size() < 16) {
                return m;
            }
            int index = 0;
            for (int col = 0; col < 4; ++col) {
                for (int row = 0; row < 4; ++row) {
                    m[col][row] = j[index++].get<float>();
                }
            }
            return m;
        }

    }  // namespace

    bool SceneSerializer::save(const RenderScene& scene, const std::string& output_path,
                               const std::string& asset_reference,
                               const SceneEnvironmentSettings* environment) {
        json root;
        root["version"]         = k_scene_version;
        root["asset_reference"] = asset_reference;
        root["entity_count"]    = scene.entityCount();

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

            // NameComponent 已单独存, 其余组件按需写
            if (const auto* transform = registry.try_get<TransformComponent>(entity)) {
                components["TransformComponent"] = {
                    {"position", vec3ToJson(transform->position)},
                    {"rotation", vec3ToJson(transform->rotation)},
                    {"scale", vec3ToJson(transform->scale)},
                    {"use_source_matrix", transform->use_source_matrix},
                    {"source_matrix", mat4ToJson(transform->source_matrix)},
                };
            }

            if (const auto* mesh = registry.try_get<MeshComponent>(entity)) {
                components["MeshComponent"] = {
                    {"index_start", mesh->index_start},
                    {"index_count", mesh->index_count},
                    {"mesh_index", mesh->mesh_index},
                };
            }

            // StaticMesh 几何来源配方 (Load 时据此重新生成)
            if (const auto* sm = registry.try_get<StaticMeshComponent>(entity)) {
                components["StaticMeshComponent"] = {
                    {"source", static_cast<uint32_t>(sm->source)},
                    {"source_path", sm->source_path},
                    {"submesh_index", sm->submesh_index},
                    {"primitive_type", sm->primitive_type},
                    {"primitive_half_extents", vec3ToJson(sm->primitive_half_extents)},
                    {"primitive_radius", sm->primitive_radius},
                    {"primitive_half_height", sm->primitive_half_height},
                    {"base_color", vec4ToJson(sm->base_color)},
                };
            }

            // SubMeshComponent: 该模型的所有 submesh 条目
            if (const auto* submesh = registry.try_get<SubMeshComponent>(entity)) {
                json entries = json::array();
                for (const auto& e : submesh->entries) {
                    entries.push_back({
                        {"index_start", e.index_start},
                        {"index_count", e.index_count},
                        {"material_index", e.material_index},
                        {"base_color_texture", e.base_color_texture},
                        {"metallic_roughness_texture", e.metallic_roughness_texture},
                        {"normal_texture", e.normal_texture},
                        {"occlusion_texture", e.occlusion_texture},
                        {"emissive_texture", e.emissive_texture},
                    });
                }
                components["SubMeshComponent"] = {{"entries", entries}};
            }

            // 贴图引用
            if (const auto* tex = registry.try_get<TextureRefComponent>(entity)) {
                components["TextureRefComponent"] = {
                    {"base_color_index", tex->base_color_index},
                    {"metallic_roughness_index", tex->metallic_roughness_index},
                    {"normal_index", tex->normal_index},
                    {"occlusion_index", tex->occlusion_index},
                    {"emissive_index", tex->emissive_index},
                };
            }

            // 纹理槽已并入 PBRMaterialComponent, 见下方序列化

            if (const auto* material = registry.try_get<MaterialComponent>(entity)) {
                components["MaterialComponent"] = {
                    {"material_index", material->material_index},
                };
            }

            if (const auto* pbr = registry.try_get<PBRMaterialComponent>(entity)) {
                components["PBRMaterialComponent"] = {
                    {"base_color_factor", vec4ToJson(pbr->base_color_factor)},
                    {"emissive_factor", vec3ToJson(pbr->emissive_factor)},
                    {"metallic_factor", pbr->metallic_factor},
                    {"roughness_factor", pbr->roughness_factor},
                    {"normal_scale", pbr->normal_scale},
                    {"occlusion_strength", pbr->occlusion_strength},
                    {"alpha_cutoff", pbr->alpha_cutoff},
                    {"alpha_mode", pbr->alpha_mode},
                    {"double_sided", pbr->double_sided},
                    {"has_alpha_texture", pbr->has_alpha_texture},
                    // ---- 贴图槽 (用户指定的路径, Load 时重新加载) ----
                    {"base_color_texture", pbr->base_color_texture},
                    {"metallic_roughness_texture", pbr->metallic_roughness_texture},
                    {"normal_texture", pbr->normal_texture},
                    {"occlusion_texture", pbr->occlusion_texture},
                    {"emissive_texture", pbr->emissive_texture},
                };
            }

            if (const auto* visibility = registry.try_get<VisibilityComponent>(entity)) {
                components["VisibilityComponent"] = {
                    {"visible", visibility->visible},
                };
            }

            // 标记组件
            if (registry.all_of<TransparentTag>(entity)) {
                components["TransparentTag"] = true;
            }

            // ---- 场景级组件: 相机 / 灯光 ----
            if (const auto* camera = registry.try_get<CameraComponent>(entity)) {
                components["CameraComponent"] = {
                    // position / rotation 由 TransformComponent 保存
                    {"move_speed", camera->move_speed},
                    {"mouse_sensitivity", camera->mouse_sensitivity},
                    {"boost_multiplier", camera->boost_multiplier},
                    {"fov_degrees", camera->fov_degrees},
                    {"near_plane", camera->near_plane},
                    {"far_plane", camera->far_plane},
                };
            }

            if (const auto* light = registry.try_get<LightComponent>(entity)) {
                components["LightComponent"] = {
                    {"type", static_cast<uint32_t>(light->type)},
                    {"color", vec3ToJson(light->color)},
                    {"intensity", light->intensity},
                    {"direction", vec3ToJson(light->direction)},
                    {"position", vec3ToJson(light->position)},
                    {"range", light->range},
                    {"enabled", light->enabled},
                };
            }

            if (const auto* ambient = registry.try_get<AmbientLightComponent>(entity)) {
                components["AmbientLightComponent"] = {
                    {"color", vec3ToJson(ambient->color)},
                    {"intensity", ambient->intensity},
                };
            }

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
                               std::string* out_asset_reference, std::string* out_error,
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

        if (out_asset_reference) {
            *out_asset_reference = root.value("asset_reference", std::string{});
        }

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

            // Transform
            if (components.contains("TransformComponent")) {
                const json& t = components["TransformComponent"];

                TransformComponent transform;
                transform.position          = jsonToVec3(t.value("position", json::array()));
                transform.rotation          = jsonToVec3(t.value("rotation", json::array()));
                transform.scale             = jsonToVec3(t.value("scale", json::array()),
                                                          glm::vec3(1.0f));
                transform.use_source_matrix = t.value("use_source_matrix", false);
                transform.source_matrix     = jsonToMat4(t.value("source_matrix", json::array()));

                registry.emplace<TransformComponent>(entity, transform);
            }

            // Mesh
            if (components.contains("MeshComponent")) {
                const json& m = components["MeshComponent"];

                MeshComponent mesh;
                mesh.index_start = m.value("index_start", 0u);
                mesh.index_count = m.value("index_count", 0u);
                mesh.mesh_index  = m.value("mesh_index", -1);

                registry.emplace<MeshComponent>(entity, mesh);
            }

            // StaticMesh 几何来源配方
            if (components.contains("StaticMeshComponent")) {
                const json& s = components["StaticMeshComponent"];

                StaticMeshComponent sm;
                sm.source                 = static_cast<GeometrySource>(
                    s.value("source", static_cast<uint32_t>(GeometrySource::Model)));
                sm.source_path            = s.value("source_path", std::string{});
                sm.submesh_index          = s.value("submesh_index", -1);
                sm.primitive_type         = s.value("primitive_type", 0u);
                sm.primitive_half_extents = jsonToVec3(
                    s.value("primitive_half_extents", json::array()), glm::vec3(0.5f));
                sm.primitive_radius       = s.value("primitive_radius", 0.5f);
                sm.primitive_half_height  = s.value("primitive_half_height", 0.5f);
                sm.base_color             = jsonToVec4(
                    s.value("base_color", json::array()), glm::vec4(0.8f));
                registry.emplace<StaticMeshComponent>(entity, sm);
            }

            // SubMeshComponent: 恢复所有 submesh 条目
            if (components.contains("SubMeshComponent")) {
                const json& s = components["SubMeshComponent"];

                SubMeshComponent submesh_comp;
                if (s.contains("entries") && s["entries"].is_array()) {
                    for (const json& e : s["entries"]) {
                        SubMeshEntry entry;
                        entry.index_start    = e.value("index_start", 0u);
                        entry.index_count    = e.value("index_count", 0u);
                        entry.material_index = e.value("material_index", -1);
                        entry.base_color_texture         = e.value("base_color_texture", -1);
                        entry.metallic_roughness_texture = e.value("metallic_roughness_texture", -1);
                        entry.normal_texture             = e.value("normal_texture", -1);
                        entry.occlusion_texture          = e.value("occlusion_texture", -1);
                        entry.emissive_texture           = e.value("emissive_texture", -1);
                        submesh_comp.entries.push_back(entry);
                    }
                }
                registry.emplace<SubMeshComponent>(entity, submesh_comp);
            }

            // 贴图引用
            if (components.contains("TextureRefComponent")) {
                const json& t = components["TextureRefComponent"];

                TextureRefComponent tex;
                tex.base_color_index         = t.value("base_color_index", -1);
                tex.metallic_roughness_index = t.value("metallic_roughness_index", -1);
                tex.normal_index             = t.value("normal_index", -1);
                tex.occlusion_index          = t.value("occlusion_index", -1);
                tex.emissive_index           = t.value("emissive_index", -1);
                registry.emplace<TextureRefComponent>(entity, tex);
            }

            // 纹理槽已并入 PBRMaterialComponent (见下)

            // Material 引用
            if (components.contains("MaterialComponent")) {
                MaterialComponent material;
                material.material_index =
                    components["MaterialComponent"].value("material_index", -1);
                registry.emplace<MaterialComponent>(entity, material);
            }

            // PBR 材质
            if (components.contains("PBRMaterialComponent")) {
                const json& p = components["PBRMaterialComponent"];

                PBRMaterialComponent pbr;
                pbr.base_color_factor =
                    jsonToVec4(p.value("base_color_factor", json::array()));
                pbr.emissive_factor   = jsonToVec3(p.value("emissive_factor", json::array()));
                pbr.metallic_factor   = p.value("metallic_factor", 1.0f);
                pbr.roughness_factor  = p.value("roughness_factor", 1.0f);
                pbr.normal_scale      = p.value("normal_scale", 1.0f);
                pbr.occlusion_strength = p.value("occlusion_strength", 1.0f);
                pbr.alpha_cutoff      = p.value("alpha_cutoff", 0.5f);
                pbr.alpha_mode        = p.value("alpha_mode", 0u);
                pbr.double_sided      = p.value("double_sided", false);
                pbr.has_alpha_texture = p.value("has_alpha_texture", false);

                // ---- 贴图槽 (用户指定的路径) ----
                pbr.base_color_texture         = p.value("base_color_texture", std::string{});
                pbr.metallic_roughness_texture = p.value("metallic_roughness_texture", std::string{});
                pbr.normal_texture             = p.value("normal_texture", std::string{});
                pbr.occlusion_texture          = p.value("occlusion_texture", std::string{});
                pbr.emissive_texture           = p.value("emissive_texture", std::string{});

                registry.emplace<PBRMaterialComponent>(entity, pbr);
            }

            // 可见性
            if (components.contains("VisibilityComponent")) {
                VisibilityComponent visibility;
                visibility.visible =
                    components["VisibilityComponent"].value("visible", true);
                registry.emplace<VisibilityComponent>(entity, visibility);
            }

            // 标记组件
            if (components.value("TransparentTag", false)) {
                registry.emplace<TransparentTag>(entity);
            }

            // ---- 场景级组件: 相机 / 灯光 ----
            if (components.contains("CameraComponent")) {
                const json& c = components["CameraComponent"];
                CameraComponent camera;
                // position / rotation 由 TransformComponent 恢复
                camera.move_speed        = c.value("move_speed", 1.5f);
                camera.mouse_sensitivity = c.value("mouse_sensitivity", 0.005f);
                camera.boost_multiplier  = c.value("boost_multiplier", 3.0f);
                camera.fov_degrees       = c.value("fov_degrees", 45.0f);
                camera.near_plane        = c.value("near_plane", 0.01f);
                camera.far_plane         = c.value("far_plane", 100.0f);
                registry.emplace<CameraComponent>(entity, camera);
            }

            if (components.contains("LightComponent")) {
                const json& l = components["LightComponent"];
                LightComponent light;
                light.type      = static_cast<LightType>(l.value("type", 0u));
                light.color     = jsonToVec3(l.value("color", json::array()));
                light.intensity = l.value("intensity", 1.0f);
                light.direction = jsonToVec3(l.value("direction", json::array()));
                light.position  = jsonToVec3(l.value("position", json::array()));
                light.range     = l.value("range", 10.0f);
                light.enabled   = l.value("enabled", true);
                registry.emplace<LightComponent>(entity, light);
            }

            if (components.contains("AmbientLightComponent")) {
                const json& a = components["AmbientLightComponent"];
                AmbientLightComponent ambient;
                ambient.color     = jsonToVec3(a.value("color", json::array()));
                ambient.intensity = a.value("intensity", 0.16f);
                registry.emplace<AmbientLightComponent>(entity, ambient);
            }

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

    bool SceneSerializer::readAssetReference(const std::string& input_path,
                                             std::string& out_asset_reference) {
        std::ifstream file(resolveScenePath(input_path));
        if (!file.is_open()) {
            return false;
        }

        json root;
        try {
            file >> root;
        } catch (const json::exception&) {
            return false;
        }

        out_asset_reference = root.value("asset_reference", std::string{});
        return true;
    }

}  // namespace Coconut


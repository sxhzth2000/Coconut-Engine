//
// scene_serializer_components.cpp: ECS 组件 <-> JSON 字段映射
//
// 每个组件的保存/恢复逻辑集中在此文件, 与场景文件 I/O 解耦。
//

#include "runtime/editor/scene_serializer_internal.h"

#include <algorithm>
#include <fstream>
#include <vector>

#include "runtime/core/base/macro.h"
#include "runtime/resource/res_type/components/components.h"

namespace Coconut {
    namespace scene_detail {

        // ---- glm <-> json ----
        json vec3ToJson(const glm::vec3& v) {
            return json::array({v.x, v.y, v.z});
        }

        glm::vec3 jsonToVec3(const json& j, const glm::vec3& fallback) {
            if (!j.is_array() || j.size() < 3) {
                return fallback;
            }
            return glm::vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
        }

        json vec4ToJson(const glm::vec4& v) {
            return json::array({v.x, v.y, v.z, v.w});
        }

        glm::vec4 jsonToVec4(const json& j, const glm::vec4& fallback) {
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

        void writeComponents(const RenderScene& scene, entt::entity entity, json& components) {
            const auto& registry = scene.registry();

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

        // StaticMesh 组件: 几何配方 + 所有 submesh (每个内嵌材质)
        if (const auto* sm = registry.try_get<StaticMeshComponent>(entity)) {
            json submeshes = json::array();
            for (const auto& sub : sm->submeshes) {
                const auto& pbr = sub.material;
                submeshes.push_back({
                    {"index_start", sub.index_start},
                    {"index_count", sub.index_count},
                    {"local_transform", mat4ToJson(sub.local_transform)},
                    // 材质 (内嵌)
                    {"material_index", pbr.material_index},
                    {"base_color_factor", vec4ToJson(pbr.base_color_factor)},
                    {"emissive_factor", vec3ToJson(pbr.emissive_factor)},
                    {"metallic_factor", pbr.metallic_factor},
                    {"roughness_factor", pbr.roughness_factor},
                    {"normal_scale", pbr.normal_scale},
                    {"occlusion_strength", pbr.occlusion_strength},
                    {"alpha_cutoff", pbr.alpha_cutoff},
                    {"alpha_mode", pbr.alpha_mode},
                    {"double_sided", pbr.double_sided},
                    {"has_alpha_texture", pbr.has_alpha_texture},
                    {"base_color_texture", pbr.base_color_texture},
                    {"metallic_roughness_texture", pbr.metallic_roughness_texture},
                    {"normal_texture", pbr.normal_texture},
                    {"occlusion_texture", pbr.occlusion_texture},
                    {"emissive_texture", pbr.emissive_texture},
                });
            }

            components["StaticMeshComponent"] = {
                {"source", static_cast<uint32_t>(sm->source)},
                {"source_path", sm->source_path},
                {"primitive_type", sm->primitive_type},
                {"primitive_half_extents", vec3ToJson(sm->primitive_half_extents)},
                {"primitive_radius", sm->primitive_radius},
                {"primitive_half_height", sm->primitive_half_height},
                {"base_color", vec4ToJson(sm->base_color)},
                {"submeshes", submeshes},
            };
        }

        // 骨骼组件 (GPU 蒙皮): 保存关节层级 + 绑定姿态 + 当前局部姿态
        if (const auto* skeleton = registry.try_get<SkeletonComponent>(entity)) {
            json joints = json::array();
            for (const SkeletonPoseJoint& joint : skeleton->joints) {
                joints.push_back({
                    {"name", joint.name},
                    {"parent", joint.parent},
                    {"bind_translation", vec3ToJson(joint.bind_translation)},
                    {"bind_rotation_degrees", vec3ToJson(joint.bind_rotation_degrees)},
                    {"bind_scale", vec3ToJson(joint.bind_scale)},
                    {"local_translation", vec3ToJson(joint.local_translation)},
                    {"local_rotation_degrees", vec3ToJson(joint.local_rotation_degrees)},
                    {"local_scale", vec3ToJson(joint.local_scale)},
                    {"inverse_bind_matrix", mat4ToJson(joint.inverse_bind_matrix)},
                });
            }
            components["SkeletonComponent"] = {
                {"name", skeleton->name},
                {"skin_index", skeleton->skin_index},
                {"import_scale", skeleton->import_scale},
                {"current_animation", skeleton->current_animation},
                {"current_time", skeleton->current_time},
                {"playback_speed", skeleton->playback_speed},
                {"playing", skeleton->playing},
                {"loop", skeleton->loop},
                {"joints", joints},
            };
        }

        if (const auto* visibility = registry.try_get<VisibilityComponent>(entity)) {
            components["VisibilityComponent"] = {
                {"visible", visibility->visible},
            };
        }

        // 刚体组件 (简单物理系统)
        if (const auto* rigid_body = registry.try_get<RigidBodyComponent>(entity)) {
            components["RigidBodyComponent"] = {
                {"motion_type", static_cast<uint32_t>(rigid_body->motion_type)},
                {"shape_type", static_cast<uint32_t>(rigid_body->shape_type)},
                {"half_extents", vec3ToJson(rigid_body->half_extents)},
                {"collider_offset", vec3ToJson(rigid_body->collider_offset)},
                {"radius", rigid_body->radius},
                {"half_height", rigid_body->half_height},
                {"mass", rigid_body->mass},
                {"friction", rigid_body->friction},
                {"restitution", rigid_body->restitution},
                {"linear_damping", rigid_body->linear_damping},
                {"angular_damping", rigid_body->angular_damping},
                {"gravity_factor", rigid_body->gravity_factor},
                {"linear_velocity", vec3ToJson(rigid_body->linear_velocity)},
                {"angular_velocity", vec3ToJson(rigid_body->angular_velocity)},
            };
        }

        // Lua 脚本组件: 只保存配置 (运行状态由 LuaSystem 重建)
        if (const auto* lua = registry.try_get<LuaScriptComponent>(entity)) {
            components["LuaScriptComponent"] = {
                {"script_path", lua->script_path},
                {"enabled", lua->enabled},
                {"auto_reload", lua->auto_reload},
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

        }

        void readComponents(const json& components, RenderScene& scene, entt::entity entity) {
            auto& registry = scene.registry();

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

        // StaticMesh 组件: 几何配方 + 所有 submesh (每个内嵌材质)
        if (components.contains("StaticMeshComponent")) {
            const json& s = components["StaticMeshComponent"];

            StaticMeshComponent sm;
            sm.source                 = static_cast<GeometrySource>(
                s.value("source", static_cast<uint32_t>(GeometrySource::Model)));
            sm.source_path            = s.value("source_path", std::string{});
            sm.primitive_type         = s.value("primitive_type", 0u);
            sm.primitive_half_extents = jsonToVec3(
                s.value("primitive_half_extents", json::array()), glm::vec3(0.5f));
            sm.primitive_radius       = s.value("primitive_radius", 0.5f);
            sm.primitive_half_height  = s.value("primitive_half_height", 0.5f);
            sm.base_color             = jsonToVec4(
                s.value("base_color", json::array()), glm::vec4(0.8f));

            if (s.contains("submeshes") && s["submeshes"].is_array()) {
                for (const json& e : s["submeshes"]) {
                    SubMesh sub;
                    sub.index_start    = e.value("index_start", 0u);
                    sub.index_count    = e.value("index_count", 0u);
                    sub.local_transform = jsonToMat4(
                        e.value("local_transform", json::array()));

                    PBRMaterialComponent& pbr = sub.material;
                    pbr.material_index      = e.value("material_index", -1);
                    pbr.base_color_factor   = jsonToVec4(e.value("base_color_factor", json::array()));
                    pbr.emissive_factor     = jsonToVec3(e.value("emissive_factor", json::array()));
                    pbr.metallic_factor     = e.value("metallic_factor", 1.0f);
                    pbr.roughness_factor    = e.value("roughness_factor", 1.0f);
                    pbr.normal_scale        = e.value("normal_scale", 1.0f);
                    pbr.occlusion_strength  = e.value("occlusion_strength", 1.0f);
                    pbr.alpha_cutoff        = e.value("alpha_cutoff", 0.5f);
                    pbr.alpha_mode          = e.value("alpha_mode", 0u);
                    pbr.double_sided        = e.value("double_sided", false);
                    pbr.has_alpha_texture   = e.value("has_alpha_texture", false);
                    pbr.base_color_texture         = e.value("base_color_texture", std::string{});
                    pbr.metallic_roughness_texture = e.value("metallic_roughness_texture", std::string{});
                    pbr.normal_texture             = e.value("normal_texture", std::string{});
                    pbr.occlusion_texture          = e.value("occlusion_texture", std::string{});
                    pbr.emissive_texture           = e.value("emissive_texture", std::string{});

                    sm.submeshes.push_back(std::move(sub));
                }
            }

            registry.emplace<StaticMeshComponent>(entity, std::move(sm));
        }

        // 骨骼组件 (GPU 蒙皮)
        if (components.contains("SkeletonComponent")) {
            const json& s = components["SkeletonComponent"];

            SkeletonComponent skeleton;
            skeleton.name         = s.value("name", std::string{"Skeleton"});
            skeleton.skin_index   = s.value("skin_index", 0);
            skeleton.import_scale = s.value("import_scale", 1.0f);
            skeleton.current_animation = s.value("current_animation", -1);
            skeleton.current_time      = s.value("current_time", 0.0f);
            skeleton.playback_speed    = s.value("playback_speed", 1.0f);
            skeleton.playing           = s.value("playing", false);
            skeleton.loop              = s.value("loop", true);

            if (s.contains("joints") && s["joints"].is_array()) {
                for (const json& j : s["joints"]) {
                    SkeletonPoseJoint joint;
                    joint.name = j.value("name", std::string{});
                    joint.parent = j.value("parent", -1);
                    joint.bind_translation = jsonToVec3(
                        j.value("bind_translation", json::array()));
                    joint.bind_rotation_degrees = jsonToVec3(
                        j.value("bind_rotation_degrees", json::array()));
                    joint.bind_scale = jsonToVec3(
                        j.value("bind_scale", json::array()), glm::vec3(1.0f));
                    joint.local_translation = jsonToVec3(
                        j.value("local_translation", json::array()));
                    joint.local_rotation_degrees = jsonToVec3(
                        j.value("local_rotation_degrees", json::array()));
                    joint.local_scale = jsonToVec3(
                        j.value("local_scale", json::array()), glm::vec3(1.0f));
                    joint.inverse_bind_matrix = jsonToMat4(
                        j.value("inverse_bind_matrix", json::array()));
                    skeleton.joints.push_back(std::move(joint));
                }
            }
            updateSkeletonPose(skeleton);
            registry.emplace<SkeletonComponent>(entity, std::move(skeleton));
        }

        // 可见性
        if (components.contains("VisibilityComponent")) {
            VisibilityComponent visibility;
            visibility.visible =
                components["VisibilityComponent"].value("visible", true);
            registry.emplace<VisibilityComponent>(entity, visibility);
        }

        // 刚体组件 (简单物理系统)
        if (components.contains("RigidBodyComponent")) {
            const json& r = components["RigidBodyComponent"];
            RigidBodyComponent rigid_body;
            rigid_body.motion_type = static_cast<RigidBodyMotionType>(
                r.value("motion_type", static_cast<uint32_t>(RigidBodyMotionType::Dynamic)));
            rigid_body.shape_type = static_cast<RigidBodyShapeType>(
                r.value("shape_type", static_cast<uint32_t>(RigidBodyShapeType::Box)));
            rigid_body.half_extents = jsonToVec3(
                r.value("half_extents", json::array()), glm::vec3(0.5f));
            rigid_body.collider_offset = jsonToVec3(
                r.value("collider_offset", json::array()), glm::vec3(0.0f));
            rigid_body.radius        = r.value("radius", 0.5f);
            rigid_body.half_height   = r.value("half_height", 0.5f);
            rigid_body.mass          = r.value("mass", 1.0f);
            rigid_body.friction      = r.value("friction", 0.4f);
            rigid_body.restitution   = r.value("restitution", 0.1f);
            rigid_body.linear_damping  = r.value("linear_damping", 0.05f);
            rigid_body.angular_damping = r.value("angular_damping", 0.05f);
            rigid_body.gravity_factor  = r.value("gravity_factor", 1.0f);
            rigid_body.linear_velocity = jsonToVec3(
                r.value("linear_velocity", json::array()), glm::vec3(0.0f));
            rigid_body.angular_velocity = jsonToVec3(
                r.value("angular_velocity", json::array()), glm::vec3(0.0f));
            registry.emplace<RigidBodyComponent>(entity, rigid_body);
        }

        // Lua 脚本组件
        if (components.contains("LuaScriptComponent")) {
            const json& l = components["LuaScriptComponent"];
            LuaScriptComponent lua;
            lua.script_path = l.value("script_path",
                                      std::string{"assert/scripts/spin.lua"});
            lua.enabled     = l.value("enabled", true);
            lua.auto_reload = l.value("auto_reload", true);
            registry.emplace<LuaScriptComponent>(entity, std::move(lua));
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

        }

    }  // namespace scene_detail
}  // namespace Coconut

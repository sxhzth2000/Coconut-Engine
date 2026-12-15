//
// RenderScene 实现
//

#include "render_scene.h"

#include <algorithm>

#include <glm/gtc/matrix_transform.hpp>

#include "runtime/core/base/macro.h"

namespace Coconut {

    std::string RenderScene::makeUniqueName(const std::string& base) const {
        // 收集所有现有名字
        std::vector<std::string> used;
        auto view = m_registry.view<const NameComponent>();
        for (auto [entity, name] : view.each()) {
            (void)entity;
            used.push_back(name.name);
        }

        auto exists = [&](const std::string& candidate) {
            return std::find(used.begin(), used.end(), candidate) != used.end();
        };

        if (!exists(base)) {
            return base;
        }

        // base_1, base_2, ...
        for (uint32_t i = 1; i < 10000; ++i) {
            const std::string candidate = base + "_" + std::to_string(i);
            if (!exists(candidate)) {
                return candidate;
            }
        }

        return base + "_x";
    }

    entt::entity RenderScene::createEntity(const std::string& name) {
        const entt::entity entity = m_registry.create();

        NameComponent name_component;
        name_component.name = makeUniqueName(name);
        m_registry.emplace<NameComponent>(entity, name_component);

        m_registry.emplace<TransformComponent>(entity);
        m_registry.emplace<WorldTransformComponent>(entity);
        m_registry.emplace<HierarchyComponent>(entity);
        m_registry.emplace<VisibilityComponent>(entity);

        return entity;
    }


    entt::entity RenderScene::duplicateEntity(entt::entity source) {
        if (!m_registry.valid(source)) {
            return entt::null;
        }

        const entt::entity target = m_registry.create();

        if (const auto* name = m_registry.try_get<NameComponent>(source)) {
            NameComponent copy = *name;
            copy.name = makeUniqueName(copy.name + "_copy");
            m_registry.emplace<NameComponent>(target, copy);
        }

        if (const auto* transform = m_registry.try_get<TransformComponent>(source)) {
            m_registry.emplace<TransformComponent>(target, *transform);
        }

        m_registry.emplace<WorldTransformComponent>(target);
        m_registry.emplace<HierarchyComponent>(target);

        // StaticMesh (含所有 submesh 与内嵌材质)
        if (const auto* sm = m_registry.try_get<StaticMeshComponent>(source)) {
            m_registry.emplace<StaticMeshComponent>(target, *sm);
        }

        if (const auto* visibility = m_registry.try_get<VisibilityComponent>(source)) {
            m_registry.emplace<VisibilityComponent>(target, *visibility);
        }

        if (m_registry.all_of<TransparentTag>(source)) {
            m_registry.emplace<TransparentTag>(target);
        }

        return target;
    }

    void RenderScene::removeEntity(entt::entity entity) {
        if (!m_registry.valid(entity)) {
            return;
        }

        if (entity == m_camera_entity) {
            m_camera_entity = entt::null;
        }
        if (entity == m_directional_light_entity) {
            m_directional_light_entity = entt::null;
        }
        if (entity == m_point_light_entity) {
            m_point_light_entity = entt::null;
        }
        if (entity == m_ambient_light_entity) {
            m_ambient_light_entity = entt::null;
        }

        m_registry.destroy(entity);
    }

    void RenderScene::setVisible(entt::entity entity, bool visible) {
        if (!m_registry.valid(entity)) {
            return;
        }

        VisibilityComponent* component = m_registry.try_get<VisibilityComponent>(entity);
        if (component) {
            component->visible = visible;
        } else {
            VisibilityComponent created;
            created.visible = visible;
            m_registry.emplace<VisibilityComponent>(entity, created);
        }
    }

    void RenderScene::clear() {
        m_registry.clear();
        m_camera_entity              = entt::null;
        m_directional_light_entity   = entt::null;
        m_point_light_entity         = entt::null;
        m_ambient_light_entity       = entt::null;
    }

    void RenderScene::ensureSceneEntities() {
        // 相机
        if (m_camera_entity == entt::null || !m_registry.valid(m_camera_entity)) {
            m_camera_entity = createEntity("MainCamera");
            m_registry.emplace<CameraComponent>(m_camera_entity, CameraComponent{});

            if (auto* transform = m_registry.try_get<TransformComponent>(m_camera_entity)) {
                transform->position = glm::vec3(0.0f, 0.5f, 1.2f);
            }
        }

        // 方向光
        if (m_directional_light_entity == entt::null ||
            !m_registry.valid(m_directional_light_entity)) {
            m_directional_light_entity = createEntity("DirectionalLight");
            LightComponent light;
            light.type      = LightType::Directional;
            light.color     = glm::vec3(1.0f, 0.96f, 0.90f);
            light.intensity = 3.2f;
            light.direction = glm::vec3(-0.35f, -1.0f, -0.55f);
            m_registry.emplace<LightComponent>(m_directional_light_entity, light);
        }

        // 点光源
        if (m_point_light_entity == entt::null || !m_registry.valid(m_point_light_entity)) {
            m_point_light_entity = createEntity("PointLight");
            LightComponent light;
            light.type      = LightType::Point;
            light.color     = glm::vec3(1.0f, 0.72f, 0.42f);
            light.intensity = 2.4f;
            light.position  = glm::vec3(0.26f, 0.32f, 0.24f);
            light.range     = 10.0f;
            m_registry.emplace<LightComponent>(m_point_light_entity, light);
        }

        // 环境光
        if (m_ambient_light_entity == entt::null || !m_registry.valid(m_ambient_light_entity)) {
            m_ambient_light_entity = createEntity("AmbientLight");
            m_registry.emplace<AmbientLightComponent>(m_ambient_light_entity,
                                                      AmbientLightComponent{});
        }
    }

    void RenderScene::syncLightsFromSettings(float sun_intensity, float ambient_intensity) {
        if (m_directional_light_entity != entt::null &&
            m_registry.valid(m_directional_light_entity)) {
            if (auto* light = m_registry.try_get<LightComponent>(m_directional_light_entity)) {
                light->intensity = sun_intensity;
            }
        }

        if (m_ambient_light_entity != entt::null && m_registry.valid(m_ambient_light_entity)) {
            if (auto* ambient =
                    m_registry.try_get<AmbientLightComponent>(m_ambient_light_entity)) {
                ambient->intensity = ambient_intensity;
            }
        }
    }

    void RenderScene::updateWorldTransforms() {
        auto view = m_registry.view<TransformComponent, WorldTransformComponent>();
        for (auto [entity, transform, world] : view.each()) {
            world.world_matrix = transform.localMatrix();
        }
    }

    void RenderScene::collectDrawCalls(const glm::vec3& camera_position,
                                       std::vector<RenderDrawCall>& opaque_draw_calls,
                                       std::vector<RenderDrawCall>& transparent_draw_calls) const {
        opaque_draw_calls.clear();
        transparent_draw_calls.clear();

        auto get_order = [this](entt::entity entity) -> uint32_t {
            const auto* order = m_registry.try_get<SceneOrderComponent>(entity);
            if (order) {
                return order->order;
            }
            return static_cast<uint32_t>(entity);
        };

        // 统一遍历 StaticMeshComponent:
        //   每个实体一个 StaticMesh, 内部 submeshes[] 每个是一个 draw call。
        //   世界矩阵 = 实体 world × submesh local_transform。
        auto view = m_registry.view<StaticMeshComponent, WorldTransformComponent>();
        for (auto [entity, static_mesh, world] : view.each()) {
            const VisibilityComponent* vis = m_registry.try_get<VisibilityComponent>(entity);
            if (vis && !vis->visible) {
                continue;
            }

            const glm::vec3 origin(world.world_matrix[3]);
            const float depth = glm::dot(camera_position - origin, camera_position - origin);

            // 透明分流下沉到 submesh: 材质是 submesh 级的, 一个模型里
            // 两者混在一起是常态 (车身不透明 + 车窗 BLEND)。
            // 之前按实体级 TransparentTag 判定, 导致同一实体只能整体透明,
            // 玻璃要么被画进 G-Buffer 变成不透明面片, 要么整车都走前向。
            // 现在 TransparentTag 只作为 UI 过滤/存档标记, 不再参与分流。
            for (const SubMesh& sub : static_mesh.submeshes) {
                if (sub.index_count == 0) {
                    continue;
                }

                RenderDrawCall draw_call{};
                draw_call.entity         = entity;
                draw_call.index_start    = sub.index_start;
                draw_call.index_count    = sub.index_count;
                draw_call.material_index = sub.material.material_index;
                draw_call.world_matrix   = world.world_matrix * sub.local_transform;
                draw_call.view_depth     = depth;
                draw_call.sort_order     = get_order(entity);

                if (sub.material.alpha_mode == 2) {  // 2 = BLEND
                    transparent_draw_calls.push_back(draw_call);
                } else {
                    opaque_draw_calls.push_back(draw_call);
                }
            }
        }

        std::sort(opaque_draw_calls.begin(), opaque_draw_calls.end(),
                  [](const RenderDrawCall& a, const RenderDrawCall& b) {
                      return a.sort_order < b.sort_order;
                  });
    }

}  // namespace Coconut

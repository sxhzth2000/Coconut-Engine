//
// RenderScene 实现
//

#include "render_scene.h"

#include <algorithm>
#include <functional>
#include <map>
#include <tuple>
#include <unordered_map>

#include <glm/gtc/matrix_transform.hpp>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/common/render_common.h"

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

        if (const auto* rigid_body = m_registry.try_get<RigidBodyComponent>(source)) {
            m_registry.emplace<RigidBodyComponent>(target, *rigid_body);
        }

        // 骨骼组件: 复制关节数据 (含当前局部姿态), 重新计算蒙皮矩阵缓存
        if (const auto* skeleton = m_registry.try_get<SkeletonComponent>(source)) {
            SkeletonComponent copy = *skeleton;
            updateSkeletonPose(copy);
            m_registry.emplace<SkeletonComponent>(target, std::move(copy));
        }

        // Lua 脚本组件: 只复制配置, 运行状态由 LuaSystem 为副本重新初始化
        if (const auto* lua = m_registry.try_get<LuaScriptComponent>(source)) {
            LuaScriptComponent copy;
            copy.script_path = lua->script_path;
            copy.enabled     = lua->enabled;
            copy.auto_reload = lua->auto_reload;
            m_registry.emplace<LuaScriptComponent>(target, std::move(copy));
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
        ++m_generation;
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

    void RenderScene::syncLightsFromSettings(float sun_intensity, float ambient_intensity,
                                             const glm::vec3& sun_direction) {
        if (m_directional_light_entity != entt::null &&
            m_registry.valid(m_directional_light_entity)) {
            if (auto* light = m_registry.try_get<LightComponent>(m_directional_light_entity)) {
                light->intensity = sun_intensity;
                light->direction = sun_direction;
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
        // 世界矩阵 = 父链上所有 local 矩阵的乘积 (HierarchyComponent::parent)。
        // 之前这里直接写 transform.localMatrix(), 完全忽略父子关系:
        // 子实体会停留在父节点的局部空间, 位置/朝向全错。
        //
        // 记忆化递归: 每条父子链只算一次, 且与实体遍历顺序无关。
        std::unordered_map<entt::entity, glm::mat4> world_cache;

        // 环保护: 层级数据损坏时最多下探 k_max_hierarchy_depth 层
        constexpr int k_max_hierarchy_depth = 64;

        std::function<glm::mat4(entt::entity, int)> resolve_world =
            [&](entt::entity entity, int depth) -> glm::mat4 {
            if (depth > k_max_hierarchy_depth) {
                LOG_WARN("updateWorldTransforms: hierarchy too deep (cycle?), entity={}",
                         static_cast<uint32_t>(entity));
                return glm::mat4(1.0f);
            }

            const auto cached = world_cache.find(entity);
            if (cached != world_cache.end()) {
                return cached->second;
            }

            glm::mat4 local(1.0f);
            if (const auto* transform = m_registry.try_get<TransformComponent>(entity)) {
                local = transform->localMatrix();
            }

            glm::mat4 parent_world(1.0f);
            if (const auto* hierarchy = m_registry.try_get<HierarchyComponent>(entity)) {
                const entt::entity parent = hierarchy->parent;
                if (parent != entt::null && parent != entity && m_registry.valid(parent)) {
                    parent_world = resolve_world(parent, depth + 1);
                }
            }

            const glm::mat4 world = parent_world * local;
            world_cache.emplace(entity, world);
            return world;
        };

        auto view = m_registry.view<WorldTransformComponent>();
        for (auto [entity, world] : view.each()) {
            world.world_matrix = resolve_world(entity, 0);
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
                draw_call.skin_index     = sub.skin_index;

                if (sub.material.alpha_mode == 2) {  // 2 = BLEND
                    transparent_draw_calls.push_back(draw_call);
                } else {
                    opaque_draw_calls.push_back(draw_call);
                }
            }
        }

        // 不透明排序: 按可合并键 (索引段 + 材质 + 蒙皮) 聚类, 让相同网格+材质的实例
        // 相邻, 供 groupOpaqueDrawCalls 合并成一次 instanced draw。
        //   - 组间顺序 = 该键首次出现的 sort_order (尽量保留原显式顺序);
        //   - 组内按 sort_order 排, 同 order 保持收集顺序。
        // 不透明写 G-Buffer 不混合, 重排不影响画面结果。
        using BatchKey = std::tuple<uint32_t, uint32_t, int32_t, int32_t>;
        auto batch_key = [](const RenderDrawCall& dc) -> BatchKey {
            return {dc.index_start, dc.index_count, dc.material_index, dc.skin_index};
        };

        std::map<BatchKey, uint32_t> key_first_order;
        for (const RenderDrawCall& dc : opaque_draw_calls) {
            const BatchKey key = batch_key(dc);
            auto it = key_first_order.find(key);
            if (it == key_first_order.end()) {
                key_first_order.emplace(key, dc.sort_order);
            } else {
                it->second = std::min(it->second, dc.sort_order);
            }
        }

        std::stable_sort(opaque_draw_calls.begin(), opaque_draw_calls.end(),
                         [&key_first_order, &batch_key](const RenderDrawCall& a,
                                                        const RenderDrawCall& b) {
                             const BatchKey ka = batch_key(a);
                             const BatchKey kb = batch_key(b);
                             if (ka != kb) {
                                 const uint32_t oa = key_first_order.find(ka)->second;
                                 const uint32_t ob = key_first_order.find(kb)->second;
                                 if (oa != ob) {
                                     return oa < ob;
                                 }
                                 return ka < kb;
                             }
                             return a.sort_order < b.sort_order;
                         });
    }


    uint32_t groupOpaqueDrawCalls(std::vector<RenderDrawCall>& draw_calls) {
        uint32_t group_count = 0;
        size_t   i           = 0;
        while (i < draw_calls.size()) {
            RenderDrawCall& head = draw_calls[i];
            head.instance_count  = 1;
            head.instance_offset = 0;

            size_t j = i + 1;
            // 组包围盒 = 组内有效实例包围盒的并集; 只要有一个实例没有有效包围盒,
            // 组头保持无效 (阴影裁剪保守不裁), 避免漏掉无包围盒的实例。
            bool      all_valid  = head.world_bounds.valid;
            glm::vec3 bounds_min = head.world_bounds.min;
            glm::vec3 bounds_max = head.world_bounds.max;

            // 相邻 + 同键 + 未超单次实例上限 才并入当前组
            while (head.index_count > 0 && j < draw_calls.size() &&
                   head.instance_count < k_mesh_per_drawcall_max_instance_count &&
                   draw_calls[j].instance_count == 1 &&
                   sameDrawBatchKey(head, draw_calls[j])) {
                RenderDrawCall& member = draw_calls[j];
                member.instance_count  = 0;  // 被吸收: 只占 slot 不单独绘制
                member.instance_offset = head.instance_count;
                ++head.instance_count;

                if (!member.world_bounds.valid) {
                    all_valid = false;
                } else if (all_valid) {
                    bounds_min = glm::min(bounds_min, member.world_bounds.min);
                    bounds_max = glm::max(bounds_max, member.world_bounds.max);
                }
                ++j;
            }

            head.world_bounds.valid = all_valid;
            if (all_valid) {
                head.world_bounds.min = bounds_min;
                head.world_bounds.max = bounds_max;
            }

            ++group_count;
            i = j;
        }
        return group_count;
    }

}  // namespace Coconut

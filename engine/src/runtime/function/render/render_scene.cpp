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

        // 逐个组件复制 (entt 的 emplace_or_replace 便于按需拷贝)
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

        if (const auto* mesh = m_registry.try_get<MeshComponent>(source)) {
            m_registry.emplace<MeshComponent>(target, *mesh);
        }

        if (const auto* material = m_registry.try_get<MaterialComponent>(source)) {
            m_registry.emplace<MaterialComponent>(target, *material);
        }

        if (const auto* pbr = m_registry.try_get<PBRMaterialComponent>(source)) {
            m_registry.emplace<PBRMaterialComponent>(target, *pbr);
        }

        if (const auto* visibility = m_registry.try_get<VisibilityComponent>(source)) {
            m_registry.emplace<VisibilityComponent>(target, *visibility);
        }

        if (m_registry.all_of<TransparentTag>(source)) {
            m_registry.emplace<TransparentTag>(target);
        }

        rebuildMaterialMap();
        return target;
    }

    void RenderScene::removeEntity(entt::entity entity) {
        if (!m_registry.valid(entity)) {
            return;
        }

        // 清除场景级实体句柄, 否则删除后 cameraEntity() 等仍返回失效实体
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
        rebuildMaterialMap();
    }

    void RenderScene::assignMesh(entt::entity entity, uint32_t index_start, uint32_t index_count,
                                 int32_t mesh_index, int32_t material_index) {
        if (!m_registry.valid(entity)) {
            return;
        }

        MeshComponent mesh;
        mesh.index_start = index_start;
        mesh.index_count = index_count;
        mesh.mesh_index  = mesh_index;
        m_registry.emplace_or_replace<MeshComponent>(entity, mesh);

        if (material_index >= 0) {
            MaterialComponent material;
            material.material_index = material_index;
            m_registry.emplace_or_replace<MaterialComponent>(entity, material);

            // 继承材质的透明标记
            if (const PBRMaterialComponent* pbr = findMaterialComponent(material_index)) {
                if (pbr->alpha_mode == 2) {
                    m_registry.emplace_or_replace<TransparentTag>(entity);
                } else {
                    m_registry.remove<TransparentTag>(entity);
                }
            }
        }

        rebuildMaterialMap();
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

    void RenderScene::attachMaterial(entt::entity entity, int32_t material_index,
                                     const glm::vec4& base_color, float metallic,
                                     float roughness) {
        if (!m_registry.valid(entity)) {
            return;
        }

        MaterialComponent material;
        material.material_index = material_index;
        m_registry.emplace_or_replace<MaterialComponent>(entity, material);

        // 若实体已有 PBR 组件 (例如场景反序列化带贴图路径), 保留其贴图槽路径,
        // 只更新材质参数; 否则新建。
        PBRMaterialComponent* existing = m_registry.try_get<PBRMaterialComponent>(entity);
        if (existing) {
            existing->base_color_factor  = base_color;
            existing->metallic_factor    = metallic;
            existing->roughness_factor   = roughness;
            existing->alpha_mode         = 0;
            existing->has_alpha_texture  = false;
            // 贴图路径字段保持不变 (base_color_texture 等)
        } else {
            PBRMaterialComponent pbr;
            pbr.base_color_factor  = base_color;
            pbr.metallic_factor    = metallic;
            pbr.roughness_factor   = roughness;
            pbr.alpha_mode         = 0;
            pbr.has_alpha_texture  = false;
            m_registry.emplace_or_replace<PBRMaterialComponent>(entity, pbr);
        }

        rebuildMaterialMap();
    }

    void RenderScene::rebuildMaterialMap() {
        m_material_entities.clear();

        auto view = m_registry.view<MaterialComponent, PBRMaterialComponent>();
        for (auto [entity, material_component, pbr] : view.each()) {
            (void)pbr;

            const int32_t index = material_component.material_index;
            if (index < 0) {
                continue;
            }

            if (index >= static_cast<int32_t>(m_material_entities.size())) {
                m_material_entities.resize(index + 1, entt::null);
            }

            if (m_material_entities[index] == entt::null) {
                m_material_entities[index] = entity;
            }
        }
    }

    void RenderScene::clear() {
        m_registry.clear();
        m_material_entities.clear();
        m_camera_entity              = entt::null;
        m_directional_light_entity   = entt::null;
        m_point_light_entity         = entt::null;
        m_ambient_light_entity       = entt::null;
    }

    void RenderScene::buildFromSceneData(const SceneData& scene) {
        clear();

        uint32_t entity_count = 0;

        // 每个材质只需要一份 PBRMaterialComponent (共享属性), 用材质索引去重
        std::vector<bool> material_instantiated(scene.materials.size(), false);

        for (size_t mesh_index = 0; mesh_index < scene.meshes.size(); ++mesh_index) {
            const StaticMeshData& mesh = scene.meshes[mesh_index];

            for (const StaticMeshData::SubMesh& submesh : mesh.m_submeshes) {
                const entt::entity entity = m_registry.create();

                // 1. 名称: mesh 名 + 实体序号, 便于在 ImGui 中区分
                NameComponent name;
                name.name = scene.meshes.size() > 1
                                ? ("Mesh_" + std::to_string(mesh_index) + "_" +
                                   std::to_string(entity_count))
                                : ("Entity_" + std::to_string(entity_count));
                m_registry.emplace<NameComponent>(entity, name);

                // 2. 变换: 直接用 glTF 节点算出的矩阵 (层级已在加载时烘焙)
                TransformComponent transform;
                transform.source_matrix     = submesh.model_matrix;
                transform.use_source_matrix = true;
                transform.position          = glm::vec3(submesh.model_matrix[3]);
                m_registry.emplace<TransformComponent>(entity, transform);

                m_registry.emplace<WorldTransformComponent>(entity);
                m_registry.emplace<HierarchyComponent>(entity);

                // 3. 网格
                MeshComponent mesh_component;
                mesh_component.index_start = submesh.index_start;
                mesh_component.index_count = submesh.index_count;
                mesh_component.mesh_index  = static_cast<int32_t>(mesh_index);
                m_registry.emplace<MeshComponent>(entity, mesh_component);

                // 4. 材质引用 + 透明标记
                MaterialComponent material_component;
                material_component.material_index = submesh.material_index;
                m_registry.emplace<MaterialComponent>(entity, material_component);

                if (submesh.material_index >= 0 &&
                    submesh.material_index < static_cast<int32_t>(scene.materials.size())) {
                    const MaterialData& material = scene.materials[submesh.material_index];

                    if (material.alpha_mode == 2) {
                        m_registry.emplace<TransparentTag>(entity);
                    }

                    // 5. PBR 属性: 同一个材质只创建一次, 记录到 m_material_entities
                    if (!material_instantiated[submesh.material_index]) {
                        PBRMaterialComponent pbr;
                        pbr.base_color_factor  = material.base_color_factor;
                        pbr.emissive_factor    = material.emissive_factor;
                        pbr.metallic_factor    = material.metallic_factor;
                        pbr.roughness_factor   = material.roughness_factor;
                        pbr.normal_scale       = material.normal_scale;
                        pbr.occlusion_strength = material.occlusion_strength;
                        pbr.alpha_cutoff       = material.alpha_cutoff;
                        pbr.alpha_mode         = static_cast<uint32_t>(material.alpha_mode);
                        pbr.double_sided       = material.double_sided;
                        pbr.has_alpha_texture  = material.base_color_texture_has_alpha;

                        m_registry.emplace<PBRMaterialComponent>(entity, pbr);
                        material_instantiated[submesh.material_index] = true;
                    }
                }

                m_registry.emplace<VisibilityComponent>(entity);

                ++entity_count;
            }
        }

        // 建立 material_index -> 实体 的映射 (每个材质取第一个遇到的实体)
        m_material_entities.clear();
        const uint32_t material_count = static_cast<uint32_t>(scene.materials.size());
        m_material_entities.resize(material_count, entt::null);

        auto view = m_registry.view<MaterialComponent, PBRMaterialComponent>();
        for (auto [entity, material_component, pbr] : view.each()) {
            const int32_t index = material_component.material_index;
            if (index >= 0 && index < static_cast<int32_t>(material_count)) {
                if (m_material_entities[index] == entt::null) {
                    m_material_entities[index] = entity;
                }
            }
        }

        // 创建默认相机/灯光实体 (场景级组件)
        ensureSceneEntities();

        LOG_INFO("RenderScene: built {} entities, {} materials",
                 m_registry.view<MeshComponent>().size(), m_material_entities.size());
    }

    void RenderScene::ensureSceneEntities() {
        // 相机
        if (m_camera_entity == entt::null || !m_registry.valid(m_camera_entity)) {
            m_camera_entity = createEntity("MainCamera");
            m_registry.emplace<CameraComponent>(m_camera_entity, CameraComponent{});

            // 位置由 TransformComponent 持有 (唯一数据源)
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
        // 当前场景没有父子层级 (glTF 的层级已在加载时烘焙进 model_matrix),
        // 因此世界矩阵 = 局部矩阵。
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

        // 显式绘制顺序: 从 SceneOrderComponent 读取, 没有则用实体 ID 兜底。
        auto get_order = [this](entt::entity entity) -> uint32_t {
            const auto* order = m_registry.try_get<SceneOrderComponent>(entity);
            if (order) {
                return order->order;
            }
            return static_cast<uint32_t>(entity);
        };

        // ---- 1. 外部模型: StaticMesh 实体 (SubMeshComponent, 多 entry 共享变换) ----
        {
            auto view = m_registry.view<SubMeshComponent, WorldTransformComponent>();
            for (auto [entity, submesh_comp, world] : view.each()) {
                const VisibilityComponent* vis = m_registry.try_get<VisibilityComponent>(entity);
                if (vis && !vis->visible) {
                    continue;
                }

                const glm::vec3 origin(world.world_matrix[3]);
                const float depth = glm::dot(camera_position - origin, camera_position - origin);

                for (const SubMeshEntry& entry : submesh_comp.entries) {
                    RenderDrawCall draw_call{};
                    draw_call.entity         = entity;
                    draw_call.index_start    = entry.index_start;
                    draw_call.index_count    = entry.index_count;
                    draw_call.material_index = entry.material_index;
                    draw_call.world_matrix   = world.world_matrix;
                    draw_call.view_depth     = depth;
                    draw_call.sort_order     = get_order(entity);

                    if (m_registry.all_of<TransparentTag>(entity)) {
                        transparent_draw_calls.push_back(draw_call);
                    } else {
                        opaque_draw_calls.push_back(draw_call);
                    }
                }
            }
        }

        // ---- 2. 内置图元 / 兼容骨架: 单个 MeshComponent = 一个 draw call ----
        {
            auto visible_view =
                m_registry.view<MeshComponent, WorldTransformComponent, MaterialComponent>();

            for (auto [entity, mesh, world, material_component] : visible_view.each()) {
                // 已由 SubMeshComponent 处理的实体跳过
                if (m_registry.all_of<SubMeshComponent>(entity)) {
                    continue;
                }

                const VisibilityComponent* visibility = m_registry.try_get<VisibilityComponent>(entity);
                if (visibility && !visibility->visible) {
                    continue;
                }

                RenderDrawCall draw_call{};
                draw_call.entity         = entity;
                draw_call.index_start    = mesh.index_start;
                draw_call.index_count    = mesh.index_count;
                draw_call.material_index = material_component.material_index;
                draw_call.world_matrix   = world.world_matrix;

                const glm::vec3 origin(world.world_matrix[3]);
                const glm::vec3 delta = camera_position - origin;
                draw_call.view_depth  = glm::dot(delta, delta);
                draw_call.sort_order  = get_order(entity);

                if (m_registry.all_of<TransparentTag>(entity)) {
                    transparent_draw_calls.push_back(draw_call);
                } else {
                    opaque_draw_calls.push_back(draw_call);
                }
            }
        }

        // 不透明物体按显式顺序排序; 透明物体由 RenderPipeline 按深度从远到近排序。
        std::sort(opaque_draw_calls.begin(), opaque_draw_calls.end(),
                  [](const RenderDrawCall& a, const RenderDrawCall& b) {
                      return a.sort_order < b.sort_order;
                  });
    }

    PBRMaterialComponent* RenderScene::findMaterialComponent(int32_t material_index) {
        if (material_index < 0 ||
            material_index >= static_cast<int32_t>(m_material_entities.size())) {
            return nullptr;
        }

        const entt::entity entity = m_material_entities[material_index];
        if (entity == entt::null || !m_registry.valid(entity)) {
            return nullptr;
        }

        return m_registry.try_get<PBRMaterialComponent>(entity);
    }

    const PBRMaterialComponent* RenderScene::findMaterialComponent(int32_t material_index) const {
        return const_cast<RenderScene*>(this)->findMaterialComponent(material_index);
    }

}  // namespace Coconut


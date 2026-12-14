//
// RenderScene: ECS 世界
//
// 持有 entt::registry, 并提供:
//   - 从 SceneData (glTF) 构建实体
//   - 每帧更新世界变换
//   - 按透明/不透明收集绘制列表
//

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <entt/entt.hpp>

#include "runtime/resource/res_type/components/components.h"
#include "runtime/function/render/render_type.h"

namespace Coconut {

    // 一个绘制调用 (由 ECS 生成)
    struct RenderDrawCall {
        entt::entity entity{entt::null};
        uint32_t     index_start{0};
        uint32_t     index_count{0};
        int32_t      material_index{-1};
        glm::mat4    world_matrix{1.0f};
        float        view_depth{0.0f};  // 与相机距离平方, 用于透明排序
        uint32_t     sort_order{0};     // 显式绘制顺序 (来自 SceneOrderComponent)
    };

    class RenderScene {
    public:
        RenderScene() = default;
        ~RenderScene() = default;

        // 清空所有实体
        void clear();

        // 从 glTF 场景数据构建实体。
        // 每个 submesh 一个实体, 携带 Transform/Mesh/Material/Name/PBRMaterial 组件。
        void buildFromSceneData(const SceneData& scene);

        // ---------------------------------------------------------------------
        // 运行时编辑
        // ---------------------------------------------------------------------

        // 新建一个空实体 (仅 Name/Transform/Visibility/World/Hierarchy)
        // name 若与现有实体重名, 自动追加 _1 / _2 后缀
        entt::entity createEntity(const std::string& name);

        // 生成不与现有实体冲突的名字
        std::string makeUniqueName(const std::string& base) const;

        // 从现有实体复制出一个新实体 (常用于"再放一个模型")
        // 返回新实体, 失败返回 entt::null
        entt::entity duplicateEntity(entt::entity source);

        // 移除实体
        void removeEntity(entt::entity entity);

        // 给实体绑定网格 + 材质 (决定它在哪个 pass 绘制)
        //   material_index 为 -1 时不写 MaterialComponent
        void assignMesh(entt::entity entity, uint32_t index_start, uint32_t index_count,
                        int32_t mesh_index, int32_t material_index);

        // 设置实体可见性
        void setVisible(entt::entity entity, bool visible);

        // 给实体附加材质组件 (内置图元用)
        void attachMaterial(entt::entity entity, int32_t material_index,
                            const glm::vec4& base_color, float metallic, float roughness);

        // 重建材质索引 -> 实体 的映射 (增删实体后调用)
        void rebuildMaterialMap();

        // ---------------------------------------------------------------------
        // 场景级实体 (相机 / 灯光)
        // ---------------------------------------------------------------------

        // 创建默认场景环境: 1 个相机 + 1 个方向光 + 1 个点光 + 1 个环境光
        // 若已存在则不重复创建
        void ensureSceneEntities();

        // 相机实体 (唯一)
        entt::entity cameraEntity() const { return m_camera_entity; }
        // 方向光实体
        entt::entity directionalLightEntity() const { return m_directional_light_entity; }
        // 点光源实体
        entt::entity pointLightEntity() const { return m_point_light_entity; }
        // 环境光实体
        entt::entity ambientLightEntity() const { return m_ambient_light_entity; }

        // 同步光照滑杆到组件 (UI 便捷控制)
        void syncLightsFromSettings(float sun_intensity, float ambient_intensity);

        // 设置场景级实体句柄 (场景反序列化时恢复)
        void setCameraEntity(entt::entity entity) { m_camera_entity = entity; }
        void setDirectionalLightEntity(entt::entity entity) { m_directional_light_entity = entity; }
        void setPointLightEntity(entt::entity entity) { m_point_light_entity = entity; }
        void setAmbientLightEntity(entt::entity entity) { m_ambient_light_entity = entity; }

        // 每帧更新世界变换 (处理父���层级)
        void updateWorldTransforms();

        // 收集绘制列表。camera_position 用于透明物体的深度排序。
        void collectDrawCalls(const glm::vec3& camera_position,
                              std::vector<RenderDrawCall>& opaque_draw_calls,
                              std::vector<RenderDrawCall>& transparent_draw_calls) const;

        // 取某个材质的 GPU uniform 数据 (供 ImGui 编辑后回写)
        PBRMaterialComponent* findMaterialComponent(int32_t material_index);
        const PBRMaterialComponent* findMaterialComponent(int32_t material_index) const;

        entt::registry& registry() { return m_registry; }
        const entt::registry& registry() const { return m_registry; }

        // 实体统计
        size_t entityCount() const { return m_registry.view<MeshComponent>().size(); }

        // 材质索引 -> 实体 的映射 (材质是共享的, 这里记录首次出现的实体)
        const std::vector<entt::entity>& materialEntities() const { return m_material_entities; }

    private:
        entt::registry m_registry;

        // material_index -> 实体 (用于在 ImGui 中按材质编辑)
        std::vector<entt::entity> m_material_entities;

        // 场景级实体
        entt::entity m_camera_entity{entt::null};
        entt::entity m_directional_light_entity{entt::null};
        entt::entity m_point_light_entity{entt::null};
        entt::entity m_ambient_light_entity{entt::null};
    };

}  // namespace Coconut


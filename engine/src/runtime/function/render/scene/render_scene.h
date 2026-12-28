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
#include "runtime/function/render/common/render_type.h"

namespace Coconut {

    // 世界空间轴对齐包围盒 (保守): 供阴影级联裁剪等可见性判断
    struct RenderBounds {
        glm::vec3 min{0.0f};
        glm::vec3 max{0.0f};
        bool      valid{false};
    };

    // 一个绘制调用 (由 ECS 生成)
    struct RenderDrawCall {
        entt::entity entity{entt::null};
        uint32_t     index_start{0};
        uint32_t     index_count{0};
        int32_t      material_index{-1};
        glm::mat4    world_matrix{1.0f};
        float        view_depth{0.0f};  // 与相机距离平方, 用于透明排序
        uint32_t     sort_order{0};     // 显式绘制顺序 (来自 SceneOrderComponent)
        // 蒙皮网格所属 skin 下标 (-1 = 非蒙皮, 顶点流权重全 0, 不做蒙皮变换)
        int32_t      skin_index{-1};
        // 每帧由 RenderResource 填充的保守世界空间 AABB (无效时不裁剪)
        RenderBounds world_bounds{};
        // 本 draw call 提交的实例数:
        //   >1  = 实例组组头 (一次 instanced draw 画组内多个实例);
        //   1   = 独立实例;
        //   0   = 已被前面的同键实例组合并吸收, 只占 storage buffer slot, 不再单独绘制。
        uint32_t     instance_count{1};
        // 实例组内第几个实例 (0 = 组头 / 独立实例)。仅用于诊断输出。
        uint32_t     instance_offset{0};
    };

    // 两个 draw call 能否合并进同一次 instanced draw:
    // 必须共用同一段索引 (同一网格) 且绑定同一材质;
    // 蒙皮与否也纳入键 (虽 shader 只看顶点权重, 但保守起见同键才合并)。
    inline bool sameDrawBatchKey(const RenderDrawCall& a, const RenderDrawCall& b) {
        return a.index_start == b.index_start && a.index_count == b.index_count &&
               a.material_index == b.material_index && a.skin_index == b.skin_index;
    }

    // 把相邻的同键不透明 draw call 合并为实例组 (原地修改, 调用前需已按可合并键聚类
    // 并已算好各实例的 world_bounds):
    //   - 组头 instance_count = 组大小 (<= k_mesh_per_drawcall_max_instance_count),
    //     成员 instance_count = 0, instance_offset = 组内序号;
    //   - 组头 world_bounds 扩展为组内所有实例包围盒的并集 (阴影裁剪按整组进行)。
    // 返回合并后的实际 draw call 数 (组数)。
    uint32_t groupOpaqueDrawCalls(std::vector<RenderDrawCall>& draw_calls);

    class RenderScene {
    public:
        RenderScene() = default;
        ~RenderScene() = default;

        // 清空所有实体
        void clear();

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

        // 设置实体可见性
        void setVisible(entt::entity entity, bool visible);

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
        void syncLightsFromSettings(float sun_intensity, float ambient_intensity,
                                    const glm::vec3& sun_direction);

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

        entt::registry& registry() { return m_registry; }
        const entt::registry& registry() const { return m_registry; }

        // 实体统计 (带几何的实体数)
        size_t entityCount() const { return m_registry.view<StaticMeshComponent>().size(); }

        // 场景代际: clear() 时递增。物理系统据此在场景整体重建/加载后
        // 丢弃旧的实体->刚体映射 (EnTT clear 后实体 ID 可能被复用)。
        uint64_t generation() const { return m_generation; }

    private:
        entt::registry m_registry;
        uint64_t       m_generation{0};

        // 场景级实体
        entt::entity m_camera_entity{entt::null};
        entt::entity m_directional_light_entity{entt::null};
        entt::entity m_point_light_entity{entt::null};
        entt::entity m_ambient_light_entity{entt::null};
    };

}  // namespace Coconut


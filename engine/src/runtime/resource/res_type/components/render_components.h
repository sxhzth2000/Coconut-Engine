// 层级 + 世界变换 + 网格引用 + 材质引用 + 可见性
#pragma once
#include "component_common.h"

namespace Coconut {
    // 层级 (父子关系)。世界矩阵 = parent.world * local
    struct HierarchyComponent {
        entt::entity parent{entt::null};
    };

    // 计算结果 (由 TransformSystem 每帧写入, 渲染 System 读取)
    struct WorldTransformComponent {
        glm::mat4 world_matrix{1.0f};
    };

    // 网格引用 + 子网格范围
    struct MeshComponent {
        uint32_t index_start{0};
        uint32_t index_count{0};
        int32_t  mesh_index{-1};  // 在 _scene.meshes 中的索引 (调试用)
    };

    // 材质引用
    struct MaterialComponent {
        int32_t material_index{-1};
    };

    // 透明标记。注意: 分流已经下沉到 submesh 材质 (alpha_mode == 2),
    // 这个组件只作为 UI 过滤 / 存档提示, 由几何重建自动维护。
    struct TransparentTag {
    };

    // 可见性开关 (编辑器可切)
    REFLECTION_TYPE(VisibilityComponent)
    STRUCT(VisibilityComponent, Fields)
    {
        REFLECTION_BODY(VisibilityComponent);
    public:
        bool visible{true};
    };
}  // namespace Coconut

// SubMesh 组件：一个 StaticMesh 实体包含的所有子网格
#pragma once
#include "component_common.h"

namespace Coconut {
    // 单个 submesh 条目 (一个 draw call 所需的全部信息)
    struct SubMeshEntry {
        uint32_t index_start{0};
        uint32_t index_count{0};
        int32_t  material_index{-1};
        // 贴图引用 (指向 _textures)
        int32_t base_color_texture{-1};
        int32_t metallic_roughness_texture{-1};
        int32_t normal_texture{-1};
        int32_t occlusion_texture{-1};
        int32_t emissive_texture{-1};
    };

    // 一个 StaticMesh 实体只挂一个 SubMeshComponent,
    // 内部 entries 是这个模型的所有 submesh (每个对应一个 draw call)。
    // 所有 submesh 共享父实体的 TransformComponent (世界矩阵)。
    // 注意: 这是纯渲染数据, 不参与反射 (std::vector<SubMeshEntry> 无 UI 编辑需求)。
    struct SubMeshComponent {
        std::vector<SubMeshEntry> entries;
    };
}  // namespace Coconut

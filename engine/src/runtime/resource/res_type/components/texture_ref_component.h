// Texture 资源引用组件：材质绑定了哪些贴图
#pragma once
#include "component_common.h"

namespace Coconut {
    // 材质贴图引用（索引指向 GlobalRenderResource._textures）。
    // -1 表示无贴图 (shader 走默认贴图)。
    REFLECTION_TYPE(TextureRefComponent)
    STRUCT(TextureRefComponent, Fields)
    {
        REFLECTION_BODY(TextureRefComponent);
    public:
        int32_t base_color_index{-1};
        int32_t metallic_roughness_index{-1};
        int32_t normal_index{-1};
        int32_t occlusion_index{-1};
        int32_t emissive_index{-1};
    };
}  // namespace Coconut

// PBR 材质属性组件 (与 GPU PBRMaterialUniformObject 对应)
#pragma once
#include "component_common.h"

namespace Coconut {
    REFLECTION_TYPE(PBRMaterialComponent)
    STRUCT(PBRMaterialComponent, Fields)
    {
        REFLECTION_BODY(PBRMaterialComponent);
    public:
        glm::vec4 base_color_factor{1.0f};
        glm::vec3 emissive_factor{0.0f};
        float     metallic_factor{1.0f};
        float     roughness_factor{1.0f};
        float     normal_scale{1.0f};
        float     occlusion_strength{1.0f};
        float     alpha_cutoff{0.5f};

        // 0: OPAQUE, 1: MASK, 2: BLEND
        uint32_t alpha_mode{0};
        bool     double_sided{false};
        bool     has_alpha_texture{false};

        // 材质是否被修改过 (改过就要回传到 GPU uniform buffer)
        bool dirty{false};
    };
}  // namespace Coconut

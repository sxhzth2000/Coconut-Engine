// PBR 材质组件 (与 GPU PBRMaterialUniformObject 对应)
//
// 同时承载"贴图槽"的文件路径 (源数据), 这样材质参数与贴图选择都在同一个
// 组件里, UI 中合并成一个 Material 面板编辑。
#pragma once
#include "component_common.h"

namespace Coconut {
    // 贴图槽位序号 (与 descriptor binding 1..5 一一对应)
    enum class TextureSlot : uint32_t {
        BaseColor         = 0,  // albedo  (binding 1)
        MetallicRoughness = 1,  //         (binding 2)
        Normal            = 2,  //         (binding 3)
        Occlusion         = 3,  //         (binding 4)
        Emissive          = 4,  //         (binding 5)
    };

    REFLECTION_TYPE(PBRMaterialComponent)
    STRUCT(PBRMaterialComponent, Fields)
    {
        REFLECTION_BODY(PBRMaterialComponent);
    public:
        // GPU 材质数组索引 (指向 RenderResource._materials)。
        // 渲染时用这个索引绑定 descriptor; -1 表示未绑定。
        int32_t material_index{-1};

        // ---- PBR 参数 (对应 GPU uniform) ----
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

        // ---- 贴图槽 (源数据: 想用哪张图) ----
        // 空字符串 = 沿用 glTF 原始贴图 / 默认贴图。
        // 在 UI 中改路径后点 Load, 引擎会为该实体独立化材质并换绑贴图。
        std::string base_color_texture;
        std::string metallic_roughness_texture;
        std::string normal_texture;
        std::string occlusion_texture;
        std::string emissive_texture;

        // 材质是否被修改过 (改过就要回传到 GPU uniform buffer)
        bool dirty{false};
    };
}  // namespace Coconut

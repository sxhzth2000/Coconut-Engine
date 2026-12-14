// 纹理槽组件：每个实体可独立指定 5 个 PBR 贴图槽位的文件路径
#pragma once
#include "component_common.h"

namespace Coconut {
    // 纹理槽位 (与 PBRMaterialUniformObject / descriptor 的 5 个贴图对应)
    enum class TextureSlot : uint32_t {
        BaseColor        = 0,  // albedo
        MetallicRoughness = 1,
        Normal           = 2,
        Occlusion        = 3,
        Emissive         = 4,
    };

    // 实体级贴图槽位配置。
    //
    // 与 TextureRefComponent 的区别:
    //   - TextureRefComponent 记录 GPU 侧的全局纹理索引 (由加载流程写入, 供显示)
    //   - 本组件记录用户指定的**文件路径**, 是"想用哪张图"的源数据
    //
    // 当用户在 UI 里改路径并点 Load, 引擎会:
    //   1. 为该实体创建独立材质副本 (不污染共享材质)
    //   2. 加载贴图并绑定到对应槽位
    //   3. 刷新材质 descriptor -> 立即生效
    //
    // 空字符串表示沿用材质原始贴图。
    REFLECTION_TYPE(TextureSlotComponent)
    STRUCT(TextureSlotComponent, Fields)
    {
        REFLECTION_BODY(TextureSlotComponent);
    public:
        std::string base_color_path;
        std::string metallic_roughness_path;
        std::string normal_path;
        std::string occlusion_path;
        std::string emissive_path;
    };
}  // namespace Coconut

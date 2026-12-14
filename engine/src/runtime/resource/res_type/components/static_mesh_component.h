// StaticMesh 资源组件：记录实体的几何来源"配方"，Load 时据此重新生成
#pragma once
#include "component_common.h"

namespace Coconut {
    // 几何来源类型
    enum class GeometrySource : uint32_t {
        Model     = 0,  // 外部 glTF/glb 模型
        Primitive = 1,  // 内置图元 (Box/Sphere/Plane/Cylinder/Capsule)
    };

    // 静态网格资源引用 / 重建配方。
    // .cscene 不存顶点数据, 只存这个"配方": Load 时按 source 重新生成几何。
    //   - Model:     loadSync(source_path) + submesh_index
    //   - Primitive: appendPrimitive(type, 参数)
    REFLECTION_TYPE(StaticMeshComponent)
    STRUCT(StaticMeshComponent, Fields)
    {
        REFLECTION_BODY(StaticMeshComponent);
    public:
        GeometrySource source{GeometrySource::Model};

        // --- Model 来源 ---
        std::string source_path;       // glTF/glb 路径
        int32_t     submesh_index{0};  // 模型内 submesh 序号 (-1 = 全部)

        // --- Primitive 来源 ---
        uint32_t primitive_type{0};             // GeometryType 的数值
        glm::vec3 primitive_half_extents{0.5f}; // Box / Plane
        float     primitive_radius{0.5f};       // Sphere / Cylinder / Capsule
        float     primitive_half_height{0.5f};  // Cylinder / Capsule

        // 基础色 (重建材质用)
        glm::vec4 base_color{0.8f, 0.8f, 0.82f, 1.0f};
    };
}  // namespace Coconut

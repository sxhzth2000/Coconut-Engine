// StaticMesh 资源组件：记录实体的几何来源"配方"与所有子网格
//
// 合并了原来的 StaticMeshComponent + SubMeshComponent + 实体级 PBRMaterialComponent。
// 一个实体只有 3 个核心组件: Name / Transform / StaticMesh。
// StaticMesh 内部 submeshes[] 每个元素是一个子网格, 拥有:
//   - 索引范围 (指向全局合并缓冲)
//   - 局部变换 (相对父实体)
//   - 材质 (PBR 参数 + 贴图槽)
#pragma once
#include "component_common.h"
#include "pbr_material_component.h"

namespace Coconut {
    // 几何来源类型
    enum class GeometrySource : uint32_t {
        Model     = 0,  // 外部 glTF/glb 模型
        Primitive = 1,  // 内置图元 (Box/Sphere/Plane/Cylinder/Capsule)
    };

    // 单个子网格
    struct SubMesh {
        uint32_t index_start{0};
        uint32_t index_count{0};

        // 子网格局部变换 (相对父实体 Transform)。默认单位矩阵 = 无额外偏移。
        glm::mat4 local_transform{1.0f};

        // 蒙皮网格所属 glTF skin 下标 (-1 = 非蒙皮网格)。
        // 蒙皮网格的 local_transform 为单位矩阵, 顶点绑定空间变换由
        // 实体上的 SkeletonComponent 经 GPU bone_matrices 完成。
        int32_t skin_index{-1};

        // 材质 (PBR 参数 + 贴图槽路径)。每个 submesh 独立一份。
        PBRMaterialComponent material;
    };

    // 静态网格资源引用 / 重建配方。
    // .cscene 不存顶点数据, 只存"配方" + submesh 结构: Load 时按 source 重新生成几何。
    //   - Model:     loadSync(source_path), 每个 submesh 一个 draw call
    //   - Primitive: appendPrimitive(type, 参数), 单个 submesh
    REFLECTION_TYPE(StaticMeshComponent)
    STRUCT(StaticMeshComponent, Fields)
    {
        REFLECTION_BODY(StaticMeshComponent);
    public:
        GeometrySource source{GeometrySource::Model};

        // --- Model 来源 ---
        std::string source_path;  // glTF/glb 路径

        // --- Primitive 来源 ---
        uint32_t primitive_type{0};             // GeometryType 的数值
        glm::vec3 primitive_half_extents{0.5f}; // Box / Plane
        float     primitive_radius{0.5f};       // Sphere / Cylinder / Capsule
        float     primitive_half_height{0.5f};  // Cylinder / Capsule

        // 图元默认色 (重建材质用)
        glm::vec4 base_color{0.8f, 0.8f, 0.82f, 1.0f};

        // 所有子网格。模型 = 多个; 图元 = 1 个。
        // 手动场景序列化处理 (scene_serializer.cpp), 反射系统跳过 (vector<SubMesh> 无 Serializer)。
        META(Disable)
        std::vector<SubMesh> submeshes;
    };
}  // namespace Coconut

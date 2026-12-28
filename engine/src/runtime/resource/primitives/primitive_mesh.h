//
// PrimitiveMesh: 内置图元网格生成
//
// 用于在场景中快速添加方块 / 球 / 平面 / 圆柱 / 胶囊，无需外部模型文件。
// 生成的数据格式与 glTF 加载结果一致（MeshVertexData + 索引），
// 因此可以直接并入统一的顶点/索引缓冲，走同一套渲染路径。
//

#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "runtime/function/render/common/render_type.h"
#include "runtime/resource/res_type/types.h"

namespace Coconut {

    struct PrimitiveMeshData {
        std::vector<MeshVertexData> vertices;
        std::vector<uint32_t>       indices;
    };

    class PrimitiveMesh {
    public:
        // 按 Geometry 描述生成网格
        static PrimitiveMeshData generate(const Geometry& geometry);

        // ---- 具体图元 ----
        // 立方体：24 顶点（每面独立法线/切线），36 索引
        static PrimitiveMeshData createBox(const glm::vec3& half_extents);

        // 球体：UV 球，segments/rings 控制细分
        static PrimitiveMeshData createSphere(float radius, uint32_t segments = 32,
                                              uint32_t rings = 16);

        // 平面：XZ 平面，法线朝 +Y
        static PrimitiveMeshData createPlane(float half_size);

        // 圆柱：侧面 + 上下盖
        static PrimitiveMeshData createCylinder(float radius, float half_height,
                                                uint32_t segments = 32);

        // 胶囊：圆柱 + 两个半球
        static PrimitiveMeshData createCapsule(float radius, float half_height,
                                               uint32_t segments = 24,
                                               uint32_t rings = 8);

        // 图元的显示名
        static const char* nameOf(GeometryType type);
    };

}  // namespace Coconut

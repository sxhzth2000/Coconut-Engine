//
// PrimitiveMesh 实现
//
// 所有图元都以原点为中心生成，法线朝外，切线沿 +U 方向。
// UV 采用常规展开（立方体每面 0..1，球体经纬映射）。
//

#include "primitive_mesh.h"

#include <cmath>

#include <glm/gtc/constants.hpp>

namespace Coconut {

    namespace {

        constexpr float k_pi = 3.14159265358979323846f;

        void addVertex(PrimitiveMeshData& mesh, const glm::vec3& position, const glm::vec3& normal,
                       const glm::vec3& tangent, const glm::vec2& uv) {
            MeshVertexData vertex{};
            vertex.position = position;
            vertex.normal   = normal;
            vertex.tangent  = tangent;
            vertex.uv       = uv;
            mesh.vertices.push_back(vertex);
        }

        // 添加一个四边形（两个三角形）。顶点索引按 a,b,c,d 顺时针。
        void addQuad(PrimitiveMeshData& mesh, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
            mesh.indices.push_back(a);
            mesh.indices.push_back(b);
            mesh.indices.push_back(c);

            mesh.indices.push_back(a);
            mesh.indices.push_back(c);
            mesh.indices.push_back(d);
        }

    }  // namespace

    const char* PrimitiveMesh::nameOf(GeometryType type) {
        switch (type) {
            case GeometryType::Box:      return "Cube";
            case GeometryType::Sphere:   return "Sphere";
            case GeometryType::Plane:    return "Plane";
            case GeometryType::Cylinder: return "Cylinder";
            case GeometryType::Capsule:  return "Capsule";
        }
        return "Primitive";
    }

    PrimitiveMeshData PrimitiveMesh::generate(const Geometry& geometry) {
        switch (geometry.type) {
            case GeometryType::Box:
                return createBox(geometry.half_extents);

            case GeometryType::Sphere:
                return createSphere(geometry.radius);

            case GeometryType::Plane:
                return createPlane(geometry.half_extents.x > 0.0f ? geometry.half_extents.x : 0.5f);

            case GeometryType::Cylinder:
                return createCylinder(geometry.radius, geometry.half_height);

            case GeometryType::Capsule:
                return createCapsule(geometry.radius, geometry.half_height);
        }

        // 兜底：单位立方体
        return createBox(glm::vec3(0.5f));
    }

    // =========================================================================
    // 立方体
    //
    // 24 个顶点（6 面 × 4），每面独立法线与切线，避免共享顶点导致光照错误。
    // =========================================================================
    PrimitiveMeshData PrimitiveMesh::createBox(const glm::vec3& half_extents) {
        PrimitiveMeshData mesh;

        const glm::vec3 h = half_extents;

        // 每个面: 法线方向, 切线方向, 四个角的偏移(相对中心)
        struct Face {
            glm::vec3 normal;
            glm::vec3 tangent;
            glm::vec3 corners[4];  // 左下、右下、右上、左上
        };

        const Face faces[6] = {
            // +X
            {{1, 0, 0}, {0, 0, -1}, {{h.x, -h.y, h.z}, {h.x, -h.y, -h.z}, {h.x, h.y, -h.z}, {h.x, h.y, h.z}}},
            // -X
            {{-1, 0, 0}, {0, 0, 1}, {{-h.x, -h.y, -h.z}, {-h.x, -h.y, h.z}, {-h.x, h.y, h.z}, {-h.x, h.y, -h.z}}},
            // +Y
            {{0, 1, 0}, {1, 0, 0}, {{-h.x, h.y, h.z}, {h.x, h.y, h.z}, {h.x, h.y, -h.z}, {-h.x, h.y, -h.z}}},
            // -Y
            {{0, -1, 0}, {1, 0, 0}, {{-h.x, -h.y, -h.z}, {h.x, -h.y, -h.z}, {h.x, -h.y, h.z}, {-h.x, -h.y, h.z}}},
            // +Z
            {{0, 0, 1}, {1, 0, 0}, {{-h.x, -h.y, h.z}, {h.x, -h.y, h.z}, {h.x, h.y, h.z}, {-h.x, h.y, h.z}}},
            // -Z
            {{0, 0, -1}, {-1, 0, 0}, {{h.x, -h.y, -h.z}, {-h.x, -h.y, -h.z}, {-h.x, h.y, -h.z}, {h.x, h.y, -h.z}}},
        };

        const glm::vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};

        for (const Face& face : faces) {
            const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());

            for (int i = 0; i < 4; ++i) {
                addVertex(mesh, face.corners[i], face.normal, face.tangent, uvs[i]);
            }

            addQuad(mesh, base, base + 1, base + 2, base + 3);
        }

        return mesh;
    }

    // =========================================================================
    // 球体（UV 球）
    // =========================================================================
    PrimitiveMeshData PrimitiveMesh::createSphere(float radius, uint32_t segments, uint32_t rings) {
        PrimitiveMeshData mesh;

        if (segments < 3) {
            segments = 3;
        }
        if (rings < 2) {
            rings = 2;
        }

        // 顶点网格: (rings+1) 行 × (segments+1) 列
        for (uint32_t ring = 0; ring <= rings; ++ring) {
            const float v   = static_cast<float>(ring) / static_cast<float>(rings);
            const float phi = v * k_pi;  // 0..π (从北极到南极)

            const float sin_phi = std::sin(phi);
            const float cos_phi = std::cos(phi);

            for (uint32_t segment = 0; segment <= segments; ++segment) {
                const float u     = static_cast<float>(segment) / static_cast<float>(segments);
                const float theta = u * 2.0f * k_pi;

                const float sin_theta = std::sin(theta);
                const float cos_theta = std::cos(theta);

                const glm::vec3 normal(sin_phi * cos_theta, cos_phi, sin_phi * sin_theta);
                const glm::vec3 position = normal * radius;

                // 切线沿经线方向（theta 递增方向）
                glm::vec3 tangent(-sin_theta, 0.0f, cos_theta);
                if (glm::length(tangent) < 1e-6f) {
                    tangent = glm::vec3(1.0f, 0.0f, 0.0f);
                }
                tangent = glm::normalize(tangent);

                addVertex(mesh, position, normal, tangent, glm::vec2(u, v));
            }
        }

        // 索引
        const uint32_t stride = segments + 1;
        for (uint32_t ring = 0; ring < rings; ++ring) {
            for (uint32_t segment = 0; segment < segments; ++segment) {
                const uint32_t a = ring * stride + segment;
                const uint32_t b = a + stride;

                // 跳过退化三角形（极点是重复顶点）
                if (ring != 0) {
                    mesh.indices.push_back(a);
                    mesh.indices.push_back(b);
                    mesh.indices.push_back(a + 1);
                }
                if (ring != rings - 1) {
                    mesh.indices.push_back(a + 1);
                    mesh.indices.push_back(b);
                    mesh.indices.push_back(b + 1);
                }
            }
        }

        return mesh;
    }

    // =========================================================================
    // 平面（XZ 平面，法线 +Y）
    // =========================================================================
    PrimitiveMeshData PrimitiveMesh::createPlane(float half_size) {
        PrimitiveMeshData mesh;

        const glm::vec3 normal(0.0f, 1.0f, 0.0f);
        const glm::vec3 tangent(1.0f, 0.0f, 0.0f);

        addVertex(mesh, {-half_size, 0.0f, half_size}, normal, tangent, {0, 1});
        addVertex(mesh, {half_size, 0.0f, half_size}, normal, tangent, {1, 1});
        addVertex(mesh, {half_size, 0.0f, -half_size}, normal, tangent, {1, 0});
        addVertex(mesh, {-half_size, 0.0f, -half_size}, normal, tangent, {0, 0});

        addQuad(mesh, 0, 1, 2, 3);
        return mesh;
    }

    // =========================================================================
    // 圆柱（侧面 + 上下盖）
    // =========================================================================
    PrimitiveMeshData PrimitiveMesh::createCylinder(float radius, float half_height,
                                                    uint32_t segments) {
        PrimitiveMeshData mesh;

        if (segments < 3) {
            segments = 3;
        }

        // ---- 侧面 ----
        for (uint32_t i = 0; i <= segments; ++i) {
            const float u     = static_cast<float>(i) / static_cast<float>(segments);
            const float theta = u * 2.0f * k_pi;

            const float cos_theta = std::cos(theta);
            const float sin_theta = std::sin(theta);

            const glm::vec3 normal(cos_theta, 0.0f, sin_theta);
            const glm::vec3 tangent(-sin_theta, 0.0f, cos_theta);

            // 下、上两个顶点
            addVertex(mesh, {cos_theta * radius, -half_height, sin_theta * radius}, normal,
                      tangent, {u, 1.0f});
            addVertex(mesh, {cos_theta * radius, half_height, sin_theta * radius}, normal, tangent,
                      {u, 0.0f});
        }

        for (uint32_t i = 0; i < segments; ++i) {
            const uint32_t a = i * 2;
            const uint32_t b = a + 1;
            const uint32_t c = a + 2;
            const uint32_t d = a + 3;

            addQuad(mesh, a, c, d, b);
        }

        // ---- 上盖 ----
        {
            const uint32_t center_index = static_cast<uint32_t>(mesh.vertices.size());
            addVertex(mesh, {0.0f, half_height, 0.0f}, {0, 1, 0}, {1, 0, 0}, {0.5f, 0.5f});

            const uint32_t ring_start = static_cast<uint32_t>(mesh.vertices.size());

            for (uint32_t i = 0; i <= segments; ++i) {
                const float theta = static_cast<float>(i) / static_cast<float>(segments) * 2.0f * k_pi;
                const float c     = std::cos(theta);
                const float s     = std::sin(theta);

                addVertex(mesh, {c * radius, half_height, s * radius}, {0, 1, 0}, {1, 0, 0},
                          {0.5f + 0.5f * c, 0.5f + 0.5f * s});
            }

            for (uint32_t i = 0; i < segments; ++i) {
                mesh.indices.push_back(center_index);
                mesh.indices.push_back(ring_start + i + 1);
                mesh.indices.push_back(ring_start + i);
            }
        }

        // ---- 下盖 ----
        {
            const uint32_t center_index = static_cast<uint32_t>(mesh.vertices.size());
            addVertex(mesh, {0.0f, -half_height, 0.0f}, {0, -1, 0}, {1, 0, 0}, {0.5f, 0.5f});

            const uint32_t ring_start = static_cast<uint32_t>(mesh.vertices.size());

            for (uint32_t i = 0; i <= segments; ++i) {
                const float theta = static_cast<float>(i) / static_cast<float>(segments) * 2.0f * k_pi;
                const float c     = std::cos(theta);
                const float s     = std::sin(theta);

                addVertex(mesh, {c * radius, -half_height, s * radius}, {0, -1, 0}, {1, 0, 0},
                          {0.5f + 0.5f * c, 0.5f + 0.5f * s});
            }

            for (uint32_t i = 0; i < segments; ++i) {
                mesh.indices.push_back(center_index);
                mesh.indices.push_back(ring_start + i);
                mesh.indices.push_back(ring_start + i + 1);
            }
        }

        return mesh;
    }

    // =========================================================================
    // 胶囊（圆柱 + 上下半球）
    // =========================================================================
    PrimitiveMeshData PrimitiveMesh::createCapsule(float radius, float half_height,
                                                   uint32_t segments, uint32_t rings) {
        PrimitiveMeshData mesh;

        if (segments < 3) {
            segments = 3;
        }
        if (rings < 2) {
            rings = 2;
        }

        // half_height 是圆柱段的一半，总高度 = 2*(half_height + radius)
        const float cylinder_half = half_height > 0.0f ? half_height : 0.0f;

        // ---- 上半天球（从北极到赤道）----
        for (uint32_t ring = 0; ring <= rings; ++ring) {
            const float v   = static_cast<float>(ring) / static_cast<float>(rings);
            const float phi = v * (k_pi * 0.5f);

            const float sin_phi = std::sin(phi);
            const float cos_phi = std::cos(phi);

            for (uint32_t segment = 0; segment <= segments; ++segment) {
                const float u     = static_cast<float>(segment) / static_cast<float>(segments);
                const float theta = u * 2.0f * k_pi;

                const float sin_theta = std::sin(theta);
                const float cos_theta = std::cos(theta);

                const glm::vec3 normal(sin_phi * cos_theta, cos_phi, sin_phi * sin_theta);
                const glm::vec3 position =
                    normal * radius + glm::vec3(0.0f, cylinder_half, 0.0f);

                glm::vec3 tangent(-sin_theta, 0.0f, cos_theta);
                if (glm::length(tangent) < 1e-6f) {
                    tangent = glm::vec3(1.0f, 0.0f, 0.0f);
                }

                addVertex(mesh, position, normal, glm::normalize(tangent), glm::vec2(u, v * 0.5f));
            }
        }

        const uint32_t upper_stride = segments + 1;
        for (uint32_t ring = 0; ring < rings; ++ring) {
            for (uint32_t segment = 0; segment < segments; ++segment) {
                const uint32_t a = ring * upper_stride + segment;
                const uint32_t b = a + upper_stride;

                if (ring != 0) {
                    mesh.indices.push_back(a);
                    mesh.indices.push_back(b);
                    mesh.indices.push_back(a + 1);
                }
                mesh.indices.push_back(a + 1);
                mesh.indices.push_back(b);
                mesh.indices.push_back(b + 1);
            }
        }

        // ---- 下半天球（赤道到南极）----
        const uint32_t lower_base = static_cast<uint32_t>(mesh.vertices.size());

        for (uint32_t ring = 0; ring <= rings; ++ring) {
            const float v   = static_cast<float>(ring) / static_cast<float>(rings);
            const float phi = k_pi * 0.5f + v * (k_pi * 0.5f);

            const float sin_phi = std::sin(phi);
            const float cos_phi = std::cos(phi);

            for (uint32_t segment = 0; segment <= segments; ++segment) {
                const float u     = static_cast<float>(segment) / static_cast<float>(segments);
                const float theta = u * 2.0f * k_pi;

                const float sin_theta = std::sin(theta);
                const float cos_theta = std::cos(theta);

                const glm::vec3 normal(sin_phi * cos_theta, cos_phi, sin_phi * sin_theta);
                const glm::vec3 position =
                    normal * radius + glm::vec3(0.0f, -cylinder_half, 0.0f);

                glm::vec3 tangent(-sin_theta, 0.0f, cos_theta);
                if (glm::length(tangent) < 1e-6f) {
                    tangent = glm::vec3(1.0f, 0.0f, 0.0f);
                }

                addVertex(mesh, position, normal, glm::normalize(tangent),
                          glm::vec2(u, 0.5f + v * 0.5f));
            }
        }

        for (uint32_t ring = 0; ring < rings; ++ring) {
            for (uint32_t segment = 0; segment < segments; ++segment) {
                const uint32_t a = lower_base + ring * upper_stride + segment;
                const uint32_t b = a + upper_stride;

                mesh.indices.push_back(a);
                mesh.indices.push_back(b);
                mesh.indices.push_back(a + 1);

                if (ring != rings - 1) {
                    mesh.indices.push_back(a + 1);
                    mesh.indices.push_back(b);
                    mesh.indices.push_back(b + 1);
                }
            }
        }

        // ---- 中间圆柱侧面 ----
        const uint32_t side_base = static_cast<uint32_t>(mesh.vertices.size());

        for (uint32_t i = 0; i <= segments; ++i) {
            const float u     = static_cast<float>(i) / static_cast<float>(segments);
            const float theta = u * 2.0f * k_pi;

            const float c = std::cos(theta);
            const float s = std::sin(theta);

            const glm::vec3 normal(c, 0.0f, s);
            const glm::vec3 tangent(-s, 0.0f, c);

            addVertex(mesh, {c * radius, -cylinder_half, s * radius}, normal, tangent, {u, 0.75f});
            addVertex(mesh, {c * radius, cylinder_half, s * radius}, normal, tangent, {u, 0.25f});
        }

        for (uint32_t i = 0; i < segments; ++i) {
            const uint32_t a = side_base + i * 2;
            const uint32_t b = a + 1;
            const uint32_t c = a + 2;
            const uint32_t d = a + 3;

            addQuad(mesh, a, c, d, b);
        }

        return mesh;
    }

}  // namespace Coconut


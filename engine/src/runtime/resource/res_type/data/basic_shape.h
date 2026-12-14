//
// 基础几何形状（Coconut）
// 原 Piccolo 版本依赖 reflection.h / math/*，这里用 glm 重写为纯 POD。
//

#pragma once

#include <cstdint>

#include <glm/glm.hpp>

namespace Coconut {

    enum class GeometryType : uint32_t {
        Box      = 0,
        Sphere   = 1,
        Capsule  = 2,
        Plane    = 3,
        Cylinder = 4,
    };

    struct Geometry {
        GeometryType type{GeometryType::Box};
        glm::vec3 half_extents{0.5f};  // Box / Plane / Cylinder
        float     radius{0.5f};        // Sphere / Capsule / Cylinder
        float     half_height{0.5f};   // Capsule / Cylinder

        static Geometry makeBox(const glm::vec3& extents = glm::vec3(0.5f)) {
            Geometry g;
            g.type = GeometryType::Box;
            g.half_extents = extents;
            return g;
        }

        static Geometry makeSphere(float r = 0.5f) {
            Geometry g;
            g.type = GeometryType::Sphere;
            g.radius = r;
            return g;
        }

        static Geometry makePlane(float half_size = 0.5f) {
            Geometry g;
            g.type = GeometryType::Plane;
            g.half_extents = glm::vec3(half_size, 0.0f, half_size);
            return g;
        }

        static Geometry makeCylinder(float r = 0.5f, float hh = 0.5f) {
            Geometry g;
            g.type = GeometryType::Cylinder;
            g.radius = r;
            g.half_height = hh;
            return g;
        }

        static Geometry makeCapsule(float r = 0.3f, float hh = 0.7f) {
            Geometry g;
            g.type = GeometryType::Capsule;
            g.radius = r;
            g.half_height = hh;
            return g;
        }
    };

}  // namespace Coconut

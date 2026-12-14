// 灯光组件
#pragma once
#include "component_common.h"

namespace Coconut {
    enum class LightType : uint32_t {
        Directional = 0,
        Point       = 1,
    };

    // 灯光组件 (挂在灯光实体上, 可有多个)
    REFLECTION_TYPE(LightComponent)
    STRUCT(LightComponent, Fields)
    {
        REFLECTION_BODY(LightComponent);
    public:
        LightType type{LightType::Directional};

        glm::vec3 color{1.0f};
        float     intensity{1.0f};

        glm::vec3 direction{-0.35f, -1.0f, -0.55f};  // 方向光
        glm::vec3 position{0.0f};                    // 点光源
        float     range{10.0f};

        bool enabled{true};
    };

    // 环境光组件 (场景全局)
    REFLECTION_TYPE(AmbientLightComponent)
    STRUCT(AmbientLightComponent, Fields)
    {
        REFLECTION_BODY(AmbientLightComponent);
    public:
        glm::vec3 color{1.0f, 0.96f, 0.90f};
        float     intensity{0.16f};
    };
}  // namespace Coconut

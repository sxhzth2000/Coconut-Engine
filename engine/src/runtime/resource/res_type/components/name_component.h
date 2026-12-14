// 实体名称组件
#pragma once
#include "component_common.h"

namespace Coconut {
    REFLECTION_TYPE(NameComponent)
    STRUCT(NameComponent, Fields)
    {
        REFLECTION_BODY(NameComponent);
    public:
        std::string name{"Entity"};
    };
}  // namespace Coconut

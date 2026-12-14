// 场景顺序组件：记录实体的显式绘制顺序
#pragma once
#include "component_common.h"

namespace Coconut {
    // 由 SceneSerializer 在反序列化时写入, 表示实体在 .cscene 中的顺序。
    // collectDrawCalls 用它排序, 使绘制顺序不依赖 EnTT 内部 view 顺序或实体 ID。
    struct SceneOrderComponent {
        uint32_t order{0};
    };
}  // namespace Coconut

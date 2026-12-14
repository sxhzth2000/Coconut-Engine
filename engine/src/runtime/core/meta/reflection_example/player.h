//
// 反射系统最简示例 —— 头文件
//
// 演示三个能力:
//   1. REFLECTION_TYPE + CLASS 标注类型
//   2. 自动生成 Serializer（无需手写 write/read）
//   3. 运行时通过 TypeMeta 反射字段并读写
//

#pragma once

#include <string>
#include <vector>

#include "runtime/core/meta/reflection/reflection.h"

namespace Coconut {

    // 一个普通 POD 类型。加两个宏即可参与反射与自动序列化。
    //
    // 注意: meta_parser 目前只处理单层 namespace, 所以类型直接放在 Coconut 下。
    REFLECTION_TYPE(Player)
    CLASS(Player, Fields)
    {
        REFLECTION_BODY(Player);

    public:
        std::string        name{"hero"};
        int                level{1};
        float              health{100.0f};
        std::vector<int>   scores{10, 20, 30};
    };

}  // namespace Coconut

//
// 组件公共依赖头
//
// 所有 ECS 组件共享的基础 include，避免每个组件文件重复。
//

#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>
#include <entt/entt.hpp>

// 反射宏: 使组件字段可被 meta_parser 提取, 供反射驱动的 ImGui 使用
#include "runtime/core/meta/reflection/reflection.h"

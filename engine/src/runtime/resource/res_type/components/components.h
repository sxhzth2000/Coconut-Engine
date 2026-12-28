//
// ECS 组件聚合头
//
// 各组件已拆分为独立文件, 本头文件统一 include 保持向后兼容:
//   #include "runtime/resource/res_type/components/components.h"
// 仍然能拿到所有组件类型。
//
// 组件只放数据 (POD), 不放逻辑; 逻辑在 System 中按 registry.view<T...>() 批量迭代。
//

#pragma once

#include "name_component.h"
#include "transform_component.h"
#include "render_components.h"
#include "camera_component.h"
#include "light_component.h"
#include "pbr_material_component.h"
#include "scene_order_component.h"
#include "static_mesh_component.h"
#include "texture_ref_component.h"
#include "reflection_test_component.h"  // 反射 UI 可视化验证组件
#include "rigid_body_component.h"       // 简单物理系统: 刚体组件
#include "skeleton_component.h"         // 骨骼 / GPU 蒙皮: 关节层级与局部姿态
#include "lua_script_component.h"       // Lua 脚本组件: 实体行为脚本

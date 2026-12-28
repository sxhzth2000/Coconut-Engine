//
// Lua 脚本组件
//
// 挂在任意实体上, 由 LuaSystem 每帧执行脚本:
//   - on_start(self)        脚本加载 (或 Reload / 文件变更重载) 后调用一次
//   - on_update(self, dt)   每帧调用, dt 为秒
//   - on_destroy(self)      组件移除 / 实体删除 / 脚本重载时调用
//
// 脚本在独立环境 (_ENV) 中运行, 不同实体的同名全局变量互不干扰。
// 可通过 self 提供的实体方法读写 Transform / 名称, 或 find_entity(name) 找到场景中其它实体。
//
// 只有配置字段参与序列化, 运行状态由 LuaSystem 每帧刷新。
//

#pragma once

#include <string>

#include "component_common.h"

namespace Coconut {

    struct LuaScriptComponent {
        // 相对工程根/可执行目录的 .lua 路径 (如 "assert/scripts/spin.lua")
        std::string script_path{"assert/scripts/spin.lua"};
        bool enabled{true};
        // 脚本文件修改时间变化时自动重新加载 (热重载)
        bool auto_reload{true};

        // ---- 运行时状态 (不序列化) ----
        // UI 请求下一次更新时强制重新加载
        bool reload_requested{false};
        // UI 正在编辑路径: 暂不按路径变化重载, 避免逐字符输入触发报错
        bool editing_path{false};
        // 脚本当前是否正常运行 (已加载且 on_update 未报错)
        bool running{false};
        // 最近一次加载/运行错误 (空 = 无错误)
        std::string last_error;
    };

}  // namespace Coconut

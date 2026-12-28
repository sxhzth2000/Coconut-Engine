//
// LuaSystem: Lua 脚本系统 (基于 Lua 5.4)
//
// 职责:
//   - 持有一个 lua_State (标准库全部打开), 注册实体 API 与日志函数
//   - 为每个带 LuaScriptComponent 的实体创建独立环境, 加载 script_path 并调用
//       on_start(self) 一次, 每帧 on_update(self, dt)
//   - 文件修改 (auto_reload) / UI Reload / 路径变化时重新加载并再次调用 on_start
//   - 组件禁用、移除或实体删除时调用 on_destroy(self) 并释放环境
//   - 脚本错误被捕获并记录到组件 last_error, 不会崩溃引擎; 出错后该脚本停止
//     执行, 直到重新加载 (修改文件 / Reload / 重新勾选 Enabled)
//
// Lua 侧 API:
//   生命周期:  function on_start(self), function on_update(self, dt), function on_destroy(self)
//              (也可以从 chunk return 一个包含这些函数的 table)
//   实体方法:  self:get_name(), self:get_position(), self:set_position(x,y,z),
//              self:get_rotation() [rad], self:set_rotation(x,y,z),
//              self:get_rotation_degrees(), self:set_rotation_degrees(x,y,z),
//              self:get_scale(), self:set_scale(x,y,z),
//              self:get_world_position(), self:is_valid()
//   全局函数:  log(...) / print(...), find_entity(name)
//

#pragma once

#include <cstddef>
#include <memory>

namespace Coconut {

    class RenderScene;

    class LuaSystem {
    public:
        LuaSystem();
        ~LuaSystem();

        LuaSystem(const LuaSystem&)            = delete;
        LuaSystem& operator=(const LuaSystem&) = delete;

        // 创建 Lua 状态并把脚本系统绑定到场景 (只保存指针, 不拥有场景)。
        // 失败返回 false。
        bool initialize(RenderScene* scene);

        // 清空全部脚本实例并关闭 Lua 状态。可重复调用。
        void shutdown();

        // 每帧调用一次: 同步实体组件变化 / 重载脚本 / 调用 on_update。
        void update(float delta_time);

        bool isInitialized() const;

        // 当前正常运行的脚本实例数量
        size_t runningCount() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> m_impl;
    };

}  // namespace Coconut

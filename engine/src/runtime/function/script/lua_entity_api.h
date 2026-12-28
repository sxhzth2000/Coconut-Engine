//
// lua_entity_api.h: Lua 实体 userdata 与基础 API (供 LuaSystem 使用)
//

#pragma once

#include <cstdint>

#include <entt/entt.hpp>
#include <lua/lua.hpp>

namespace Coconut {
    namespace lua_api {

        // 实体 userdata 的 metatable 名
        constexpr const char* k_entity_metatable = "Coconut.LuaEntity";

        // 实体方法需要的数据: registry 指针 + 实体句柄。
        // 所有方法在使用前都会通过 registry->valid() 校验, 实体被删除后安全返回默认值。
        struct LuaEntityUserdata {
            entt::registry* registry{nullptr};
            uint32_t        entity_id{0};

            bool valid() const {
                return registry != nullptr &&
                       registry->valid(static_cast<entt::entity>(entity_id));
            }

            entt::entity entity() const {
                return static_cast<entt::entity>(entity_id);
            }
        };

        // 注册实体 metatable (方法 / 比较 / tostring) 与全局 log / print
        void openEntityLibrary(lua_State* L);

        // 带 traceback 的 Lua 错误处理函数
        int traceback(lua_State* L);

    }  // namespace lua_api
}  // namespace Coconut

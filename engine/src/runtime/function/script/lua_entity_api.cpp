//
// lua_entity_api.cpp: Lua 实体 userdata 方法、全局 log/print 与错误处理
//

#include "runtime/function/script/lua_entity_api.h"

#include <string>

#include "runtime/core/base/macro.h"
#include "runtime/resource/res_type/components/components.h"

namespace Coconut {
    namespace lua_api {

        namespace {

        static LuaEntityUserdata* checkEntity(lua_State* L) {
            return static_cast<LuaEntityUserdata*>(luaL_checkudata(L, 1, k_entity_metatable));
        }

        static TransformComponent* checkTransform(LuaEntityUserdata* ud) {
            if (ud == nullptr || !ud->valid()) {
                return nullptr;
            }
            return ud->registry->try_get<TransformComponent>(ud->entity());
        }

        static int entityGetName(lua_State* L) {
            auto* ud = checkEntity(L);
            if (!ud->valid()) {
                lua_pushstring(L, "");
                return 1;
            }
            const auto* name = ud->registry->try_get<NameComponent>(ud->entity());
            lua_pushstring(L, name != nullptr ? name->name.c_str() : "");
            return 1;
        }

        static int entityGetPosition(lua_State* L) {
            auto*               ud = checkEntity(L);
            TransformComponent* t  = checkTransform(ud);
            if (t == nullptr) {
                lua_pushnumber(L, 0.0);
                lua_pushnumber(L, 0.0);
                lua_pushnumber(L, 0.0);
            } else {
                lua_pushnumber(L, static_cast<lua_Number>(t->position.x));
                lua_pushnumber(L, static_cast<lua_Number>(t->position.y));
                lua_pushnumber(L, static_cast<lua_Number>(t->position.z));
            }
            return 3;
        }

        static int entitySetPosition(lua_State* L) {
            auto*               ud = checkEntity(L);
            TransformComponent* t  = checkTransform(ud);
            const lua_Number    x  = luaL_checknumber(L, 2);
            const lua_Number    y  = luaL_checknumber(L, 3);
            const lua_Number    z  = luaL_checknumber(L, 4);
            if (t == nullptr) {
                lua_pushboolean(L, 0);
                return 1;
            }
            t->use_source_matrix = false;
            t->position = glm::vec3(static_cast<float>(x), static_cast<float>(y),
                                    static_cast<float>(z));
            lua_pushboolean(L, 1);
            return 1;
        }

        static int entityGetRotation(lua_State* L) {
            auto*               ud = checkEntity(L);
            TransformComponent* t  = checkTransform(ud);
            const glm::vec3     r  = t != nullptr ? t->rotation : glm::vec3(0.0f);
            lua_pushnumber(L, static_cast<lua_Number>(r.x));
            lua_pushnumber(L, static_cast<lua_Number>(r.y));
            lua_pushnumber(L, static_cast<lua_Number>(r.z));
            return 3;
        }

        static int entitySetRotation(lua_State* L) {
            auto*               ud = checkEntity(L);
            TransformComponent* t  = checkTransform(ud);
            const lua_Number    x  = luaL_checknumber(L, 2);
            const lua_Number    y  = luaL_checknumber(L, 3);
            const lua_Number    z  = luaL_checknumber(L, 4);
            if (t == nullptr) {
                lua_pushboolean(L, 0);
                return 1;
            }
            t->use_source_matrix = false;
            t->rotation = glm::vec3(static_cast<float>(x), static_cast<float>(y),
                                    static_cast<float>(z));
            lua_pushboolean(L, 1);
            return 1;
        }

        static int entityGetRotationDegrees(lua_State* L) {
            auto*               ud = checkEntity(L);
            TransformComponent* t  = checkTransform(ud);
            const glm::vec3     r  = t != nullptr ? glm::degrees(t->rotation) : glm::vec3(0.0f);
            lua_pushnumber(L, static_cast<lua_Number>(r.x));
            lua_pushnumber(L, static_cast<lua_Number>(r.y));
            lua_pushnumber(L, static_cast<lua_Number>(r.z));
            return 3;
        }

        static int entitySetRotationDegrees(lua_State* L) {
            auto*               ud = checkEntity(L);
            TransformComponent* t  = checkTransform(ud);
            const lua_Number    x  = luaL_checknumber(L, 2);
            const lua_Number    y  = luaL_checknumber(L, 3);
            const lua_Number    z  = luaL_checknumber(L, 4);
            if (t == nullptr) {
                lua_pushboolean(L, 0);
                return 1;
            }
            t->use_source_matrix = false;
            t->rotation = glm::radians(glm::vec3(static_cast<float>(x), static_cast<float>(y),
                                                 static_cast<float>(z)));
            lua_pushboolean(L, 1);
            return 1;
        }

        static int entityGetScale(lua_State* L) {
            auto*               ud = checkEntity(L);
            TransformComponent* t  = checkTransform(ud);
            const glm::vec3     s  = t != nullptr ? t->scale : glm::vec3(1.0f);
            lua_pushnumber(L, static_cast<lua_Number>(s.x));
            lua_pushnumber(L, static_cast<lua_Number>(s.y));
            lua_pushnumber(L, static_cast<lua_Number>(s.z));
            return 3;
        }

        static int entitySetScale(lua_State* L) {
            auto*               ud = checkEntity(L);
            TransformComponent* t  = checkTransform(ud);
            const lua_Number    x  = luaL_checknumber(L, 2);
            const lua_Number    y  = luaL_checknumber(L, 3);
            const lua_Number    z  = luaL_checknumber(L, 4);
            if (t == nullptr) {
                lua_pushboolean(L, 0);
                return 1;
            }
            t->use_source_matrix = false;
            t->scale = glm::vec3(static_cast<float>(x), static_cast<float>(y),
                                 static_cast<float>(z));
            lua_pushboolean(L, 1);
            return 1;
        }

        static int entityGetWorldPosition(lua_State* L) {
            auto* ud = checkEntity(L);
            if (!ud->valid()) {
                lua_pushnumber(L, 0.0);
                lua_pushnumber(L, 0.0);
                lua_pushnumber(L, 0.0);
                return 3;
            }
            glm::vec3 pos(0.0f);
            if (const auto* world =
                    ud->registry->try_get<WorldTransformComponent>(ud->entity())) {
                pos = glm::vec3(world->world_matrix[3]);
            } else if (const auto* t = ud->registry->try_get<TransformComponent>(ud->entity())) {
                pos = t->position;
            }
            lua_pushnumber(L, static_cast<lua_Number>(pos.x));
            lua_pushnumber(L, static_cast<lua_Number>(pos.y));
            lua_pushnumber(L, static_cast<lua_Number>(pos.z));
            return 3;
        }

        static int entityIsValid(lua_State* L) {
            auto* ud = checkEntity(L);
            lua_pushboolean(L, ud->valid() ? 1 : 0);
            return 1;
        }

        static int entityToString(lua_State* L) {
            auto* ud = checkEntity(L);
            std::string label = "LuaEntity(";
            if (ud->valid()) {
                if (const auto* name = ud->registry->try_get<NameComponent>(ud->entity())) {
                    label += name->name;
                    label += " #";
                }
            } else {
                label += "invalid #";
            }
            label += std::to_string(ud->entity_id);
            label += ")";
            lua_pushstring(L, label.c_str());
            return 1;
        }

        static int entityEquals(lua_State* L) {
            const auto* a = static_cast<const LuaEntityUserdata*>(
                luaL_testudata(L, 1, k_entity_metatable));
            const auto* b = static_cast<const LuaEntityUserdata*>(
                luaL_testudata(L, 2, k_entity_metatable));
            lua_pushboolean(L, (a != nullptr && b != nullptr && a->registry == b->registry &&
                                a->entity_id == b->entity_id)
                                   ? 1
                                   : 0);
            return 1;
        }


        static int luaLog(lua_State* L) {
            const int   n = lua_gettop(L);
            std::string out;
            for (int i = 1; i <= n; ++i) {
                size_t      len = 0;
                const char* s   = luaL_tolstring(L, i, &len);
                if (i > 1) {
                    out += '\t';
                }
                if (s != nullptr) {
                    out.append(s, len);
                }
                lua_pop(L, 1);
            }
            LOG_INFO("[Lua] {}", out);
            return 0;
        }

        static int luaTraceback(lua_State* L) {
            const char* msg = lua_tostring(L, 1);
            if (msg == nullptr) {
                if (luaL_callmeta(L, 1, "__tostring") &&
                    lua_type(L, -1) == LUA_TSTRING) {
                    return 1;
                }
                msg = lua_pushfstring(L, "(error object is a %s value)",
                                      luaL_typename(L, 1));
            }
            luaL_traceback(L, L, msg, 1);
            return 1;
        }

        static const luaL_Reg* entityMethods() {
            static const luaL_Reg k_methods[] = {
                {"get_name", entityGetName},
                {"get_position", entityGetPosition},
                {"set_position", entitySetPosition},
                {"get_rotation", entityGetRotation},
                {"set_rotation", entitySetRotation},
                {"get_rotation_degrees", entityGetRotationDegrees},
                {"set_rotation_degrees", entitySetRotationDegrees},
                {"get_scale", entityGetScale},
                {"set_scale", entitySetScale},
                {"get_world_position", entityGetWorldPosition},
                {"is_valid", entityIsValid},
                {nullptr, nullptr},
            };
            return k_methods;
        }


        }  // namespace

        void openEntityLibrary(lua_State* L) {
            // 实体 metatable: __index 指向方法表
            luaL_newmetatable(L, k_entity_metatable);
            lua_newtable(L);
            for (const luaL_Reg* reg = entityMethods(); reg->name != nullptr; ++reg) {
                lua_pushcfunction(L, reg->func);
                lua_setfield(L, -2, reg->name);
            }
            lua_setfield(L, -2, "__index");
            lua_pushcfunction(L, entityToString);
            lua_setfield(L, -2, "__tostring");
            lua_pushcfunction(L, entityEquals);
            lua_setfield(L, -2, "__eq");
            lua_pop(L, 1);

            // 全局: log / print (统一走日志系统)
            lua_pushcfunction(L, luaLog);
            lua_setglobal(L, "log");
            lua_pushcfunction(L, luaLog);
            lua_setglobal(L, "print");
        }

        int traceback(lua_State* L) {
            return luaTraceback(L);
        }

    }  // namespace lua_api
}  // namespace Coconut

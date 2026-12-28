//
// LuaSystem 实现 (Lua 5.4 C API)
//

#include "lua_system.h"
#include "runtime/function/script/lua_entity_api.h"

#include <filesystem>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>

#include <lua/lua.hpp>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/scene/render_scene.h"
#include "runtime/resource/res_type/components/components.h"

namespace Coconut {
    using namespace lua_api;

    namespace {

        // 查找脚本文件: 依次尝试原路径 (相对当前工作目录/exe 目录) 与 "engine/<path>"
        // (兼容从源码目录启动)。找不到返回空字符串。
        std::string resolveScriptPath(const std::string& path) {
            namespace fs = std::filesystem;
            if (path.empty()) {
                return {};
            }
            std::error_code ec;
            fs::path        p(path);
            if (p.is_absolute()) {
                return fs::is_regular_file(p, ec) ? p.string() : std::string{};
            }
            if (fs::is_regular_file(p, ec)) {
                return p.string();
            }
            const fs::path engine_path = fs::path("engine") / p;
            if (fs::is_regular_file(engine_path, ec)) {
                return engine_path.string();
            }
            return {};
        }

    }  // namespace

    struct LuaSystem::Impl {
        struct Instance {
            int env_ref{LUA_NOREF};
            int start_ref{LUA_NOREF};
            int update_ref{LUA_NOREF};
            int destroy_ref{LUA_NOREF};

            std::string loaded_path;
            std::filesystem::file_time_type mtime{};
            bool        has_mtime{false};

            // on_start 已成功执行 (用于决定是否调用 on_destroy)
            bool        started{false};
            // 加载 / on_start / on_update 出错后置位, 直到重新加载
            bool        failed{false};
            std::string error;
        };

        RenderScene* scene{nullptr};
        lua_State*   L{nullptr};
        int          traceback_ref{LUA_NOREF};

        uint64_t scene_generation{0};
        bool     generation_initialized{false};

        std::unordered_map<uint32_t, Instance> instances;

        // ---------------------------------------------------------------------
        // Lua 辅助
        // ---------------------------------------------------------------------
        void unrefRef(int& ref) {
            if (L != nullptr && ref != LUA_NOREF) {
                luaL_unref(L, LUA_REGISTRYINDEX, ref);
            }
            ref = LUA_NOREF;
        }

        void pushEntity(uint32_t key) {
            auto* ud = static_cast<LuaEntityUserdata*>(
                lua_newuserdatauv(L, sizeof(LuaEntityUserdata), 0));
            ud->registry  = &scene->registry();
            ud->entity_id = key;
            luaL_setmetatable(L, k_entity_metatable);
        }

        // 调用注册表中的函数 LuaFunc(self [, dt])。
        // 函数栈布局: [errfunc][func][self][dt?], 出错时捕获错误消息并清理栈。
        bool callEntityFunction(uint32_t key, int func_ref, bool pass_dt, float dt,
                                std::string& out_error) {
            const int base = lua_gettop(L);

            lua_rawgeti(L, LUA_REGISTRYINDEX, traceback_ref);  // errfunc
            lua_rawgeti(L, LUA_REGISTRYINDEX, func_ref);       // func
            pushEntity(key);                                   // self
            int nargs = 1;
            if (pass_dt) {
                lua_pushnumber(L, static_cast<lua_Number>(dt));
                nargs = 2;
            }

            const int rc = lua_pcall(L, nargs, 0, base + 1);
            if (rc != LUA_OK) {
                const char* msg = lua_tostring(L, -1);
                out_error       = msg != nullptr ? msg : "unknown Lua error";
                lua_settop(L, base);
                return false;
            }
            lua_settop(L, base);
            return true;
        }

        // 加载脚本文件: 创建独立环境、编译 chunk 并绑定 _ENV、提取生命周期函数。
        // 成功时填好 inst 中的 refs / loaded_path / mtime (不调用 on_start)。
        bool loadInstance(uint32_t key, const std::string& resolved, Instance& inst) {
            (void)key;
            const int base = lua_gettop(L);

            // 1. 独立环境表 env, 元表 __index 指向全局表 _G (可访问 math/string/table 等)
            lua_newtable(L);
            lua_newtable(L);
            lua_pushglobaltable(L);
            lua_setfield(L, -2, "__index");
            lua_setmetatable(L, -2);
            const int env_idx = lua_gettop(L);

            // 2. 编译脚本, 把 chunk 的 _ENV upvalue 指向 env
            if (luaL_loadfile(L, resolved.c_str()) != LUA_OK) {
                const char* msg = lua_tostring(L, -1);
                inst.error      = msg != nullptr ? msg : "failed to compile script";
                lua_settop(L, base);
                return false;
            }
            const int fn_idx = lua_gettop(L);
            lua_pushvalue(L, env_idx);
            lua_setupvalue(L, fn_idx, 1);  // 无 upvalue 时返回 nullptr, 用 settop 兜底清理
            lua_settop(L, fn_idx);

            // 3. 执行 chunk, 捕获错误并带 traceback
            lua_rawgeti(L, LUA_REGISTRYINDEX, traceback_ref);  // handler
            lua_insert(L, fn_idx);                             // handler 放到函数下面
            const int rc = lua_pcall(L, 0, 1, fn_idx);
            if (rc != LUA_OK) {
                const char* msg = lua_tostring(L, -1);
                inst.error      = msg != nullptr ? msg : "script execution error";
                lua_settop(L, base);
                return false;
            }
            const int result_idx = lua_gettop(L);
            const bool from_table = lua_istable(L, result_idx);

            // 4. 查找生命周期函数: 优先使用 chunk 返回的 table, 否则使用 env 中的全局函数
            auto grab = [&](const char* name) -> int {
                if (from_table) {
                    lua_getfield(L, result_idx, name);
                } else {
                    lua_getfield(L, env_idx, name);
                }
                int ref = LUA_NOREF;
                if (lua_isfunction(L, -1)) {
                    ref = luaL_ref(L, LUA_REGISTRYINDEX);
                } else {
                    lua_pop(L, 1);
                }
                return ref;
            };
            inst.start_ref   = grab("on_start");
            inst.update_ref  = grab("on_update");
            inst.destroy_ref = grab("on_destroy");

            // 5. 把 env 收进注册表 (函数闭包的 _ENV 也会保持它存活)
            lua_settop(L, env_idx);
            inst.env_ref = luaL_ref(L, LUA_REGISTRYINDEX);
            lua_settop(L, base);
            return true;
        }

        // 释放一个脚本实例; 必要时调用 on_destroy(self)。
        void destroyInstance(uint32_t key, Instance& inst, bool call_destroy) {
            if (call_destroy && inst.started && inst.destroy_ref != LUA_NOREF && L != nullptr) {
                std::string err;
                if (!callEntityFunction(key, inst.destroy_ref, false, 0.0f, err)) {
                    LOG_WARN("[Lua] entity {} on_destroy error: {}", key, err);
                }
            }
            unrefRef(inst.start_ref);
            unrefRef(inst.update_ref);
            unrefRef(inst.destroy_ref);
            unrefRef(inst.env_ref);
            inst = Instance{};
        }

        // 加载失败时写入组件状态并只记录一次日志 (避免每帧刷屏)
        void reportLoadError(LuaScriptComponent& comp, uint32_t key, const std::string& error) {
            if (comp.last_error != error) {
                LOG_ERROR("[Lua] entity {} script '{}': {}", key, comp.script_path, error);
            }
            comp.running    = false;
            comp.last_error = error;
        }

        // ---- 全局 find_entity: 通过闭包捕获的 Impl* 访问场景 ----
        static int luaFindEntity(lua_State* L) {
            auto* impl = static_cast<Impl*>(lua_touserdata(L, lua_upvalueindex(1)));
            if (impl == nullptr || impl->scene == nullptr) {
                lua_pushnil(L);
                return 1;
            }
            const char* name = luaL_checkstring(L, 1);
            auto&       reg  = impl->scene->registry();
            auto        view = reg.view<NameComponent>();
            for (auto [entity, comp] : view.each()) {
                if (comp.name == name) {
                    impl->pushEntity(static_cast<uint32_t>(entity));
                    return 1;
                }
            }
            lua_pushnil(L);
            return 1;
        }

        bool initLuaState() {
            L = luaL_newstate();
            if (L == nullptr) {
                return false;
            }
            luaL_openlibs(L);

            // 错误处理函数 (带 traceback)
            lua_pushcfunction(L, lua_api::traceback);
            traceback_ref = luaL_ref(L, LUA_REGISTRYINDEX);

            // 实体 metatable + 全局 log/print
            lua_api::openEntityLibrary(L);

            // 全局 find_entity
            lua_pushlightuserdata(L, this);
            lua_pushcclosure(L, luaFindEntity, 1);
            lua_setglobal(L, "find_entity");
            return true;
        }

        void update(float delta_time) {
            if (L == nullptr || scene == nullptr) {
                return;
            }
            auto& reg = scene->registry();

            // 场景整体重建/加载 (clear 使 generation 递增): 丢弃所有旧实例
            if (!generation_initialized || scene_generation != scene->generation()) {
                for (auto& [inst_key, inst] : instances) {
                    destroyInstance(inst_key, inst, false);
                }
                instances.clear();
                scene_generation       = scene->generation();
                generation_initialized = true;
            }

            // 先刷新一次世界矩阵: on_start 里的 self:get_world_position() 以及脚本
            // 读取其它实体世界坐标时, 拿到的就是当前帧最新值 (而不是初始单位矩阵)。
            scene->updateWorldTransforms();

            // 1. 清理已失效的实例 (实体删除 / 组件移除 / 组件禁用)
            for (auto it = instances.begin(); it != instances.end();) {
                const entt::entity  entity = static_cast<entt::entity>(it->first);
                const bool          valid  = reg.valid(entity);
                LuaScriptComponent* comp =
                    valid ? reg.try_get<LuaScriptComponent>(entity) : nullptr;
                const bool keep = comp != nullptr && comp->enabled;
                if (!keep) {
                    destroyInstance(it->first, it->second, valid && comp != nullptr);
                    it = instances.erase(it);
                } else {
                    ++it;
                }
            }

            // 2. 遍历所有脚本组件: 按需加载 / 重载 / 调用 on_update
            auto view = reg.view<LuaScriptComponent>();
            for (auto [entity, comp] : view.each()) {
                const uint32_t key = static_cast<uint32_t>(entity);
                comp.running       = false;

                if (!comp.enabled) {
                    comp.last_error.clear();
                    continue;
                }

                // UI 正在编辑路径: 保持现状, 等编辑结束再按最终路径重载
                if (comp.editing_path) {
                    const auto it = instances.find(key);
                    comp.running  = it != instances.end() && !it->second.failed &&
                                   it->second.started;
                    continue;
                }

                const std::string resolved = resolveScriptPath(comp.script_path);
                if (resolved.empty()) {
                    const auto it = instances.find(key);
                    if (it != instances.end()) {
                        destroyInstance(key, it->second, true);
                        instances.erase(it);
                    }
                    reportLoadError(comp, key,
                                    comp.script_path.empty()
                                        ? std::string("script path is empty")
                                        : "script file not found: " + comp.script_path);
                    continue;
                }

                std::error_code ec;
                const auto mtime = std::filesystem::last_write_time(resolved, ec);
                const bool has_mtime = !ec;

                auto it = instances.find(key);
                bool need_load = (it == instances.end());
                if (!need_load) {
                    Instance& inst = it->second;
                    if (comp.reload_requested || inst.loaded_path != resolved) {
                        need_load = true;
                    } else if (comp.auto_reload && has_mtime &&
                               (!inst.has_mtime || mtime != inst.mtime)) {
                        need_load = true;
                    }
                }

                if (need_load) {
                    if (it != instances.end()) {
                        destroyInstance(key, it->second, true);
                        instances.erase(it);
                    }
                    comp.reload_requested = false;

                    Instance fresh;
                    fresh.loaded_path = resolved;
                    fresh.mtime       = mtime;
                    fresh.has_mtime   = has_mtime;

                    bool ok = loadInstance(key, resolved, fresh);
                    if (ok) {
                        if (fresh.start_ref != LUA_NOREF) {
                            std::string err;
                            if (!callEntityFunction(key, fresh.start_ref, false, 0.0f, err)) {
                                fresh.failed = true;
                                fresh.error  = "on_start: " + err;
                                ok           = false;
                            } else {
                                fresh.started = true;
                            }
                        } else {
                            fresh.started = true;
                        }
                    }

                    const auto inserted = instances.emplace(key, std::move(fresh));
                    if (!ok) {
                        reportLoadError(comp, key, inserted.first->second.error);
                        continue;
                    }
                    LOG_INFO("[Lua] entity {} loaded '{}' (on_start={}, on_update={}, "
                             "on_destroy={})",
                             key, comp.script_path,
                             inserted.first->second.start_ref != LUA_NOREF ? "yes" : "no",
                             inserted.first->second.update_ref != LUA_NOREF ? "yes" : "no",
                             inserted.first->second.destroy_ref != LUA_NOREF ? "yes" : "no");
                } else if (comp.reload_requested) {
                    comp.reload_requested = false;
                }

                Instance& inst = instances[key];
                if (inst.failed) {
                    comp.running    = false;
                    comp.last_error = inst.error;
                    continue;
                }

                if (inst.update_ref != LUA_NOREF) {
                    std::string err;
                    if (!callEntityFunction(key, inst.update_ref, true, delta_time, err)) {
                        inst.failed = true;
                        inst.error  = "on_update: " + err;
                        LOG_ERROR("[Lua] entity {} script '{}': {}", key, comp.script_path,
                                  inst.error);
                        comp.running    = false;
                        comp.last_error = inst.error;
                        continue;
                    }
                }

                comp.running = true;
                comp.last_error.clear();
            }
        }

        void shutdown() {
            if (L != nullptr && scene != nullptr) {
                auto& reg = scene->registry();
                for (auto& [key, inst] : instances) {
                    const entt::entity entity = static_cast<entt::entity>(key);
                    destroyInstance(key, inst, reg.valid(entity));
                }
            }
            instances.clear();
            if (L != nullptr) {
                lua_close(L);
                L             = nullptr;
                traceback_ref = LUA_NOREF;
            }
            scene                  = nullptr;
            generation_initialized = false;
            scene_generation       = 0;
        }
    };

    LuaSystem::LuaSystem() : m_impl(std::make_unique<Impl>()) {}

    LuaSystem::~LuaSystem() {
        if (m_impl) {
            m_impl->shutdown();
        }
    }

    bool LuaSystem::initialize(RenderScene* scene) {
        if (scene == nullptr) {
            LOG_ERROR("[Lua] initialize: scene is null");
            return false;
        }
        if (m_impl->L != nullptr) {
            m_impl->shutdown();
        }
        m_impl->scene = scene;
        if (!m_impl->initLuaState()) {
            LOG_ERROR("[Lua] failed to create Lua state");
            m_impl->scene = nullptr;
            return false;
        }
        m_impl->scene_generation       = scene->generation();
        m_impl->generation_initialized = true;
        LOG_INFO("[Lua] LuaSystem initialized ({})", LUA_RELEASE);
        return true;
    }

    void LuaSystem::shutdown() {
        if (m_impl) {
            m_impl->shutdown();
        }
    }

    void LuaSystem::update(float delta_time) {
        if (m_impl) {
            m_impl->update(delta_time);
        }
    }

    bool LuaSystem::isInitialized() const {
        return m_impl && m_impl->L != nullptr;
    }

    size_t LuaSystem::runningCount() const {
        if (!m_impl) {
            return 0;
        }
        size_t count = 0;
        for (const auto& [key, inst] : m_impl->instances) {
            (void)key;
            if (!inst.failed && inst.started) {
                ++count;
            }
        }
        return count;
    }

}  // namespace Coconut

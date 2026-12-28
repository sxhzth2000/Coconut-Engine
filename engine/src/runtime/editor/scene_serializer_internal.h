//
// scene_serializer_internal.h: SceneSerializer 内部共享工具 (不对外暴露)
//
// 主文件 scene_serializer.cpp 负责文件 I/O 与实体遍历;
// scene_serializer_components.cpp 负责各 ECS 组件 <-> JSON 的字段映射。
//

#pragma once

#include <filesystem>
#include <string>

#include <nlohmann/json.hpp>

#include "runtime/function/render/scene/render_scene.h"

namespace Coconut {
    namespace scene_detail {

        using json = nlohmann::json;

        constexpr const char* k_scene_version = "1.0";

        // 场景文件路径解析 (相对路径优先当前目录, 其次 engine/ 前缀)
        std::filesystem::path resolveScenePath(const std::string& path);

        // ---- glm <-> json ----
        json vec3ToJson(const glm::vec3& v);
        glm::vec3 jsonToVec3(const json& j, const glm::vec3& fallback = glm::vec3(0.0f));
        json vec4ToJson(const glm::vec4& v);
        glm::vec4 jsonToVec4(const json& j, const glm::vec4& fallback = glm::vec4(1.0f));
        json mat4ToJson(const glm::mat4& m);
        glm::mat4 jsonToMat4(const json& j);

        // 写出实体的所有组件 (Name / SceneOrder 由调用方处理)
        void writeComponents(const RenderScene& scene, entt::entity entity, json& components);

        // 从 JSON 恢复实体的所有组件 (Name / SceneOrder 由调用方处理)
        void readComponents(const json& components, RenderScene& scene, entt::entity entity);

    }  // namespace scene_detail
}  // namespace Coconut

//
// UIPass: 模型加载、内置图元创建与 SubMesh 材质编辑
//

#include "runtime/function/render/pass/ui_pass.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>

#include "runtime/core/base/file_dialog.h"
#include "runtime/core/base/macro.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/resource/render_resource.h"
#include "runtime/function/render/scene/render_scene.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/resource/primitives/primitive_mesh.h"

namespace Coconut {

    // -------------------------------------------------------------------------
    // 动态加载外部模型 (glTF / glb)
    //
    // 流程: AssetManager 解析 -> 追加顶点/索引到 GPU (每个 submesh 建材质)
    //       -> 创建实体 (StaticMeshComponent + 可选 SkeletonComponent)
    // -------------------------------------------------------------------------
    void UIPass::loadModel(const std::string& path) {
        if (!m_render_scene || !m_render_resource) {
            m_scene_status = "Cannot load model: resource not bound";
            return;
        }

        auto asset_manager = g_runtime_global_context.m_resource_manager;
        if (!asset_manager) {
            m_scene_status = "Cannot load model: AssetManager unavailable";
            return;
        }

        // 1. 通过 AssetManager 直接解析 glTF/GLB 源文件
        std::string error;
        auto scene_data = asset_manager->loadSync(path, &error);
        if (!scene_data) {
            m_scene_status = "Load model failed: " + error;
            LOG_ERROR("UIPass::loadModel: {}", error);
            return;
        }

        // 2. 追加顶点/索引到 GPU, 每个 submesh 创建材质
        if (scene_data->meshes.empty()) {
            m_scene_status = "Load model failed: scene has no meshes";
            LOG_ERROR("UIPass::loadModel: scene has no meshes: {}", path);
            return;
        }

        std::vector<RenderResource::AppendedSubMesh> submeshes;
        if (!m_render_resource->appendScene(*scene_data, submeshes)) {
            m_scene_status = "Load model failed: cannot append to GPU";
            return;
        }

        // 3. 一个 StaticMesh = 一个实体, 所有 submesh 内嵌其中 (每个含独立材质)
        const std::string model_name = std::filesystem::path(path).stem().string();
        const entt::entity entity = m_render_scene->createEntity(model_name);
        auto& registry = m_render_scene->registry();

        StaticMeshComponent static_mesh;
        static_mesh.source      = GeometrySource::Model;
        static_mesh.source_path = path;

        for (const auto& sub : submeshes) {
            SubMesh entry;
            entry.index_start     = sub.index_start;
            entry.index_count     = sub.index_count;
            // glTF 节点的世界变换: 顶点是节点局部坐标, 少了这一句车轮/指针
            // 会全部堆到模型原点 (每个 submesh 只能共用实体的那一个矩阵)。
            entry.local_transform = sub.local_transform;
            entry.skin_index       = sub.skin_index;
            entry.material.material_index      = sub.material_index;
            entry.material.base_color_factor   = sub.base_color;
            entry.material.metallic_factor     = 0.0f;
            entry.material.roughness_factor    = 0.55f;
            // 透明属性必须从 glTF 材质复制过来: syncMaterials() 每帧用组件值
            // 覆盖 GPU uniform, 少了这几行 alpha_mode 会被打回 0 (OPAQUE),
            // 玻璃就在 G-Buffer 里被画成不透明面片。
            entry.material.alpha_mode        = sub.alpha_mode;
            entry.material.double_sided      = sub.double_sided;
            entry.material.has_alpha_texture = sub.has_alpha_texture;
            // 贴图槽路径留空 = 沿用 glTF 原始贴图 (appendScene 已按材质索引绑定好 view)。
            // 不能用 "gltf" 占位: applyTextureSlotsFromComponents 会把非空路径当文件
            // 去 loadTextureToPool("gltf")，导致 "can't fopen" 报错。
            entry.material.base_color_texture         = "";
            entry.material.metallic_roughness_texture = "";
            entry.material.normal_texture             = "";
            entry.material.occlusion_texture          = "";
            entry.material.emissive_texture           = "";
            static_mesh.submeshes.push_back(std::move(entry));
        }

        // 有 BLEND 子网格 -> 打上透明标记 (UI 过滤 / 存档用)。
        const bool any_transparent =
            std::any_of(submeshes.begin(), submeshes.end(),
                        [](const RenderResource::AppendedSubMesh& s) { return s.alpha_mode == 2; });
        if (any_transparent) {
            registry.emplace_or_replace<TransparentTag>(entity);
        }

        registry.emplace<StaticMeshComponent>(entity, std::move(static_mesh));

        // 蒙皮网格: 从 glTF skin 构建骨骼组件 (关节层级 / 绑定姿态 / 逆绑定矩阵)。
        // 之后每帧由 RenderPipeline 按 local TRS 重算蒙皮矩阵并在 GPU 顶点着色器完成蒙皮。
        int32_t skin_index = -1;
        for (const auto& sub : submeshes) {
            if (sub.skin_index >= 0) {
                skin_index = sub.skin_index;
                break;
            }
        }
        bool        has_skeleton = false;
        std::string skeleton_info;
        if (skin_index >= 0) {
            SkeletonComponent skeleton;
            if (buildSkeletonFromScene(*scene_data, skin_index, skeleton)) {
                LOG_INFO("UIPass::loadModel: skeleton '{}' built ({} joints, {} animations) from '{}'",
                         skeleton.name, skeleton.joints.size(), skeleton.animations.size(), path);
                skeleton_info = " + skeleton '" + skeleton.name + "' (" +
                                std::to_string(skeleton.joints.size()) + " joints)";
                if (!skeleton.animations.empty()) {
                    skeleton_info += ", " + std::to_string(skeleton.animations.size()) +
                                     " animations";
                    const bool has_default =
                        skeleton.current_animation >= 0 &&
                        skeleton.current_animation <
                            static_cast<int32_t>(skeleton.animations.size());
                    if (has_default) {
                        skeleton_info += ", playing '" +
                                         skeleton.animations[static_cast<size_t>(
                                             skeleton.current_animation)].name + "'";
                    }
                }
                has_skeleton = true;
                registry.emplace<SkeletonComponent>(entity, std::move(skeleton));
            } else {
                LOG_WARN("UIPass::loadModel: skin {} found but failed to build skeleton '{}'",
                         skin_index, path);
            }
        }

        const int created = static_cast<int>(submeshes.size());

        // 选中新加载的实体, 方便直接在 Inspector 中查看/编辑 (例如骨骼面板)
        if (created > 0) {
            selectEntity(entity);
        }
        m_scene_status = "Loaded model: " + std::to_string(created) + " submeshes from " + path +
                         (has_skeleton ? skeleton_info : std::string{});
        LOG_INFO("UIPass::loadModel: {} submeshes loaded from {}", created, path);
    }


    // -------------------------------------------------------------------------
    // 添加一个内置图元实体
    //
    // 流程: 生成网格 -> 追加到 GPU 缓冲 -> 创建材质 -> 创建实体
    // -------------------------------------------------------------------------
    void UIPass::addPrimitiveEntity(GeometryType type, const RigidBodyComponent* rigid_body,
                                    const glm::vec3* spawn_position) {
        if (!m_render_scene || !m_render_resource) {
            m_scene_status = "Cannot add primitive: resource not bound";
            return;
        }

        // 1. 按类型准备几何与默认颜色
        Geometry    geometry;
        glm::vec4   base_color(0.8f, 0.8f, 0.82f, 1.0f);
        std::string name;

        switch (type) {
            case GeometryType::Box:
                geometry   = Geometry::makeBox(glm::vec3(0.5f));
                base_color = glm::vec4(0.85f, 0.55f, 0.35f, 1.0f);  // 橙
                name       = "Cube";
                break;

            case GeometryType::Sphere:
                geometry   = Geometry::makeSphere(0.5f);
                base_color = glm::vec4(0.45f, 0.70f, 0.90f, 1.0f);  // 蓝
                name       = "Sphere";
                break;

            case GeometryType::Plane:
                geometry   = Geometry::makePlane(1.0f);
                // 平面默认铺地板贴图 (见下方 sub.material), 基础色因子用白色避免染色
                base_color = glm::vec4(1.0f);
                name       = "Plane";
                break;

            case GeometryType::Cylinder:
                geometry   = Geometry::makeCylinder(0.4f, 0.5f);
                base_color = glm::vec4(0.75f, 0.75f, 0.45f, 1.0f);  // 黄
                name       = "Cylinder";
                break;

            case GeometryType::Capsule:
                geometry   = Geometry::makeCapsule(0.3f, 0.5f);
                base_color = glm::vec4(0.70f, 0.50f, 0.80f, 1.0f);  // 紫
                name       = "Capsule";
                break;
        }

        // 2. 追加到 GPU
        uint32_t index_start    = 0;
        uint32_t index_count    = 0;
        int32_t  material_index = -1;

        if (!m_render_resource->appendPrimitive(geometry, base_color, index_start, index_count,
                                                material_index)) {
            m_scene_status = "Failed to append primitive";
            LOG_ERROR("UIPass::addPrimitiveEntity: appendPrimitive failed");
            return;
        }

        // 3. 创建实体
        const entt::entity entity = m_render_scene->createEntity(name);

        // 3b. StaticMesh: 几何配方 + 单个 submesh (内嵌材质)
        StaticMeshComponent recipe;
        recipe.source                  = GeometrySource::Primitive;
        recipe.primitive_type          = static_cast<uint32_t>(type);
        recipe.primitive_half_extents  = geometry.half_extents;
        recipe.primitive_radius        = geometry.radius;
        recipe.primitive_half_height   = geometry.half_height;
        recipe.base_color              = base_color;

        SubMesh sub;
        sub.index_start    = index_start;
        sub.index_count    = index_count;
        sub.local_transform = glm::mat4(1.0f);
        sub.material.material_index    = material_index;
        sub.material.base_color_factor = base_color;
        sub.material.metallic_factor   = 0.0f;
        sub.material.roughness_factor  = 0.55f;

        // 平面默认关联内置地板贴图 (漫反射 + 粗糙度), 不再是纯色白模。
        // UV 由 RenderResource::syncMaterials() 自动切到世界空间平铺, 实体放大/旋转后
        // 贴图按 2m 一格自动重复, 纹素密度不变。
        if (type == GeometryType::Plane) {
            sub.material.base_color_texture         = "assert/textures/interior_tiles_diff_1k.jpg";
            sub.material.metallic_roughness_texture = "assert/textures/interior_tiles_rough_1k.exr";
            sub.material.base_color_factor          = base_color;
            sub.material.metallic_factor            = 0.0f;
            sub.material.roughness_factor           = 1.0f;
        }

        recipe.submeshes.push_back(std::move(sub));

        // 新材质创建时绑定的是默认白模贴图; appendPrimitive 不会触发
        // applyTextureSlotsFromComponents(), 这里立刻加载并绑上地板贴图,
        // 否则要等下一次场景重建才显示。
        if (type == GeometryType::Plane && material_index >= 0) {
            const auto& mat = recipe.submeshes[0].material;
            m_render_resource->setMaterialTexture(material_index, 0, mat.base_color_texture);
            m_render_resource->setMaterialTexture(material_index, 1,
                                                  mat.metallic_roughness_texture);
        }

        m_render_scene->registry().emplace<StaticMeshComponent>(entity, std::move(recipe));

        // 初始位置: 平面铺在 y=0 (网面中心下移 0.5), 其它图元抬高 0.5 避免与地面穿插;
        // 调用方给了 spawn_position 时以它为准 (例如物理演示物体错开摆放)。
        if (auto* transform = m_render_scene->registry().try_get<TransformComponent>(entity)) {
            transform->use_source_matrix = false;
            if (spawn_position != nullptr) {
                transform->position = *spawn_position;
            } else {
                transform->position = (type == GeometryType::Plane)
                                          ? glm::vec3(0.0f, -0.5f, 0.0f)
                                          : glm::vec3(0.0f, 0.5f, 0.0f);
            }
        }

        // 可选: 同时挂上刚体组件 (由 PhysicsSystem 在下一次 update 创建 Jolt 刚体)
        if (rigid_body != nullptr) {
            m_render_scene->registry().emplace<RigidBodyComponent>(entity, *rigid_body);
        }

        selectEntity(entity);
        m_scene_status = "Added " + name;
    }


    // -------------------------------------------------------------------------
    // SubMesh 列表 (每个 submesh: 局部变换 + 内嵌材质/贴图)
    // -------------------------------------------------------------------------
    void UIPass::buildSubMeshList(entt::entity entity) {
        if (!m_render_scene) {
            return;
        }

        auto& registry = m_render_scene->registry();
        auto* sm = registry.try_get<StaticMeshComponent>(entity);
        if (!sm || sm->submeshes.empty()) {
            return;
        }

        const size_t count = sm->submeshes.size();
        char header[128];
        std::snprintf(header, sizeof(header), "SubMeshes (%zu mesh%s)", count,
                      count == 1 ? "" : "es");

        if (!ImGui::CollapsingHeader(header)) {
            return;
        }

        ImGui::TextDisabled("  %zu submesh(es), each with its own transform + material", count);

        for (size_t i = 0; i < count; ++i) {
            SubMesh& sub = sm->submeshes[i];

            ImGui::PushID(static_cast<int>(i));
            ImGui::Separator();

            char title[64];
            std::snprintf(title, sizeof(title), "SubMesh #%zu", i);
            if (ImGui::TreeNode(title)) {
                // ---- 几何信息 ----
                ImGui::Text("index range: %u .. %u  (%u indices)",
                            sub.index_start, sub.index_start + sub.index_count,
                            sub.index_count);
                ImGui::Text("triangle count: %u", sub.index_count / 3);
                ImGui::Text("material index: %d", sub.material.material_index);

                // ---- 子网格变换 ----
                if (ImGui::TreeNode("Transform (submesh local)")) {
                    glm::mat4& m = sub.local_transform;
                    // 平移 = 第 3 列 xyz
                    float pos[3] = {m[3].x, m[3].y, m[3].z};
                    if (ImGui::DragFloat3("position", pos, 0.01f)) {
                        m[3].x = pos[0]; m[3].y = pos[1]; m[3].z = pos[2];
                    }
                    // 缩放 = 各列长度
                    float scl[3] = {
                        glm::length(glm::vec3(m[0])),
                        glm::length(glm::vec3(m[1])),
                        glm::length(glm::vec3(m[2]))
                    };
                    if (ImGui::DragFloat3("scale", scl, 0.01f, 0.01f)) {
                        for (int c = 0; c < 3; ++c) {
                            const float len = glm::length(glm::vec3(m[c]));
                            if (len > 1e-6f) {
                                const float s = scl[c] / len;
                                m[c].x *= s; m[c].y *= s; m[c].z *= s;
                            }
                        }
                    }
                    ImGui::TreePop();
                }

                // ---- 材质 (内嵌, 每个 submesh 独立) ----
                if (ImGui::TreeNode("Material")) {
                    PBRMaterialComponent& pbr = sub.material;

                    ImGui::ColorEdit4("base color", &pbr.base_color_factor.x);
                    ImGui::ColorEdit3("emissive", &pbr.emissive_factor.x);
                    ImGui::DragFloat("metallic", &pbr.metallic_factor, 0.01f, 0.0f, 1.0f);
                    ImGui::DragFloat("roughness", &pbr.roughness_factor, 0.01f, 0.0f, 1.0f);
                    ImGui::DragFloat("normal scale", &pbr.normal_scale, 0.01f, 0.0f, 4.0f);
                    ImGui::DragFloat("occlusion", &pbr.occlusion_strength, 0.01f, 0.0f, 1.0f);
                    ImGui::DragFloat("alpha cutoff", &pbr.alpha_cutoff, 0.01f, 0.0f, 1.0f);
                    ImGui::Checkbox("double sided", &pbr.double_sided);

                    // 贴图槽 (每个 submesh 独立, slot 编号与 GPU 绑定点一致)
                    ImGui::Separator();
                    ImGui::TextDisabled("Textures");

                    const struct {
                        const char* label;
                        std::string* path;
                        uint32_t     slot;
                    } slots[] = {
                        {"base color", &pbr.base_color_texture, 0},
                        {"metallic-roughness", &pbr.metallic_roughness_texture, 1},
                        {"normal", &pbr.normal_texture, 2},
                        {"occlusion", &pbr.occlusion_texture, 3},
                        {"emissive", &pbr.emissive_texture, 4},
                    };

                    for (const auto& slot : slots) {
                        ImGui::PushID(static_cast<int>(slot.slot));
                        if (ImGui::TreeNode(slot.label)) {
                            char buf[256];
                            std::snprintf(buf, sizeof(buf), "%s", slot.path->c_str());
                            ImGui::SetNextItemWidth(-130.0f);
                            if (ImGui::InputText("##path", buf, sizeof(buf))) {
                                *slot.path = buf;
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Browse")) {
                                const std::string picked =
                                    openFileDialog("选择贴图", FileFilters::Image(), "png");
                                if (!picked.empty()) {
                                    *slot.path = toProjectRelative(picked);
                                }
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Load") && pbr.material_index >= 0 &&
                                m_render_resource != nullptr) {
                                // 材质被同模型的多个实例共享时, 先分离出独占副本再换贴图
                                pbr.material_index =
                                    m_render_resource->detachMaterialIfShared(pbr.material_index);
                                m_render_resource->setMaterialTexture(pbr.material_index,
                                                                      slot.slot, *slot.path);
                            }
                            ImGui::TreePop();
                        }
                        ImGui::PopID();
                    }

                    ImGui::TreePop();
                }

                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }

}  // namespace Coconut

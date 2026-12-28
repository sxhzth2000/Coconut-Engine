//
// 骨骼组件实现: glTF skin -> SkeletonComponent, 局部姿态 -> 蒙皮矩阵
//

#include "skeleton_component.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <functional>
#include <unordered_map>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/common/render_type.h"
#include "runtime/resource/res_type/components/skeleton_animation_internal.h"

namespace Coconut {
    using namespace skeleton_detail;



    glm::mat4 composeJointLocalMatrix(const glm::vec3& translation,
                                      const glm::vec3& rotation_degrees,
                                      const glm::vec3& scale) {
        glm::mat4 m = glm::translate(glm::mat4(1.0f), translation);
        // R = Rz * Ry * Rx
        m = glm::rotate(m, glm::radians(rotation_degrees.z), glm::vec3(0.0f, 0.0f, 1.0f));
        m = glm::rotate(m, glm::radians(rotation_degrees.y), glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::rotate(m, glm::radians(rotation_degrees.x), glm::vec3(1.0f, 0.0f, 0.0f));
        m = glm::scale(m, scale);
        return m;
    }

    void decomposeJointLocalMatrix(const glm::mat4& matrix,
                                   glm::vec3& out_translation,
                                   glm::vec3& out_rotation_degrees,
                                   glm::vec3& out_scale) {
        out_translation = glm::vec3(matrix[3]);

        glm::vec3 cx(matrix[0]);
        glm::vec3 cy(matrix[1]);
        glm::vec3 cz(matrix[2]);

        out_scale.x = glm::length(cx);
        out_scale.y = glm::length(cy);
        out_scale.z = glm::length(cz);

        // 负缩放 / 奇异矩阵的处理: 保持至少一个正轴, 防止行列式变号
        const float det = glm::determinant(glm::mat3(matrix));
        if (det < 0.0f) {
            out_scale.x = -out_scale.x;
        }

        const float sx = (std::abs(out_scale.x) > 1e-8f) ? out_scale.x : 1.0f;
        const float sy = (std::abs(out_scale.y) > 1e-8f) ? out_scale.y : 1.0f;
        const float sz = (std::abs(out_scale.z) > 1e-8f) ? out_scale.z : 1.0f;

        const glm::vec3 r0 = cx / sx;
        const glm::vec3 r1 = cy / sy;
        const glm::vec3 r2 = cz / sz;

        // R = [r0 r1 r2] (列向量), 对应 R = Rz * Ry * Rx:
        //   matrix[0] = (cos(y)cos(z), cos(y)sin(z), -sin(y))
        //   matrix[1] = (..., ..., cos(y)sin(x))
        //   matrix[2] = (..., ..., cos(y)cos(x))
        // 注意 glm::rotate 采用右手系标准矩阵, 这里 y 取 -r0.z,
        // x/z 也必须是正号, 否则会把绑定姿态的旋转整体取反。
        const float sin_y = glm::clamp(-r0.z, -1.0f, 1.0f);
        const float y     = std::asin(sin_y);

        float x = 0.0f;
        float z = 0.0f;
        if (std::abs(sin_y) < 0.9999f) {
            x = std::atan2(r1.z, r2.z);
            z = std::atan2(r0.y, r0.x);
        } else {
            // 万向锁: cos(y) ~= 0, 令 z = 0, 由 x 吸收
            // 此时 matrix[1] = (sign*sin(x), cos(x), 0), sign = +1 (y=+90°) / -1 (y=-90°)
            const float sign = (sin_y >= 0.0f) ? 1.0f : -1.0f;
            x = std::atan2(sign * r1.x, r1.y);
            z = 0.0f;
        }

        out_rotation_degrees = glm::degrees(glm::vec3(x, y, z));
    }

    void updateSkeletonPose(SkeletonComponent& skeleton) {
        const size_t count = skeleton.joints.size();
        if (count == 0) {
            return;
        }

        constexpr int k_max_depth = 256;

        for (size_t i = 0; i < count; ++i) {
            SkeletonPoseJoint& joint = skeleton.joints[i];

            // 从当前关节往根走, 把沿途 local 矩阵依次左乘起来
            glm::mat4 world = composeJointLocalMatrix(joint.local_translation,
                                                      joint.local_rotation_degrees,
                                                      joint.local_scale);

            int32_t parent = joint.parent;
            int     guard  = 0;
            while (parent >= 0 && parent < static_cast<int32_t>(count) &&
                   static_cast<size_t>(parent) != i && guard < k_max_depth) {
                const SkeletonPoseJoint& parent_joint = skeleton.joints[static_cast<size_t>(parent)];
                const glm::mat4 parent_local =
                    composeJointLocalMatrix(parent_joint.local_translation,
                                            parent_joint.local_rotation_degrees,
                                            parent_joint.local_scale);
                world = parent_local * world;
                parent = parent_joint.parent;
                ++guard;
            }

            joint.world_matrix = world;
            joint.skin_matrix  = world * joint.inverse_bind_matrix;
        }
    }

    void resetSkeletonToBindPose(SkeletonComponent& skeleton) {
        skeleton.playing = false;
        for (SkeletonPoseJoint& joint : skeleton.joints) {
            joint.local_translation      = joint.bind_translation;
            joint.local_rotation_degrees = joint.bind_rotation_degrees;
            joint.local_scale            = joint.bind_scale;
        }
        updateSkeletonPose(skeleton);
    }

    void buildSkeletonAnimationsFromScene(const SceneData& scene, int32_t skin_index,
                                          SkeletonComponent& skeleton) {
        skeleton.animations.clear();

        if (skin_index < 0 || skin_index >= static_cast<int32_t>(scene.skins.size())) {
            return;
        }
        const SkeletonData& skin = scene.skins[static_cast<size_t>(skin_index)];
        const size_t        joint_count = skin.joints.size();
        if (joint_count == 0) {
            return;
        }

        // node index -> joint index (动画轨道按节点寻址, 蒙皮按关节数组寻址)
        std::unordered_map<int, int32_t> node_to_joint;
        node_to_joint.reserve(joint_count * 2);
        for (size_t j = 0; j < joint_count; ++j) {
            const int32_t node_index = skin.joints[j].node_index;
            if (node_index >= 0) {
                node_to_joint[static_cast<int>(node_index)] = static_cast<int32_t>(j);
            }
        }

        for (const AnimationClip& src_clip : scene.animations) {
            SkeletonAnimationClip clip;
            clip.name = src_clip.name.empty()
                            ? ("Clip_" + std::to_string(skeleton.animations.size()))
                            : src_clip.name;
            clip.duration = src_clip.duration;

            for (const AnimationChannel& src_channel : src_clip.channels) {
                if (src_channel.path != AnimationChannel::Path::Translation &&
                    src_channel.path != AnimationChannel::Path::Rotation &&
                    src_channel.path != AnimationChannel::Path::Scale) {
                    continue;
                }
                const auto it = node_to_joint.find(src_channel.target_node);
                if (it == node_to_joint.end()) {
                    continue;
                }
                if (src_channel.times.empty() || src_channel.values.empty()) {
                    continue;
                }

                SkeletonAnimationChannel channel;
                channel.joint_index = it->second;
                if (src_channel.path == AnimationChannel::Path::Translation) {
                    channel.path            = 0;
                    channel.value_dimension = 3;
                } else if (src_channel.path == AnimationChannel::Path::Rotation) {
                    channel.path            = 1;
                    channel.value_dimension = 4;
                } else {
                    channel.path            = 2;
                    channel.value_dimension = 3;
                }
                channel.interpolation = src_channel.interpolation;
                channel.times         = src_channel.times;
                channel.values        = src_channel.values;

                const size_t expected = channel.times.size() * channel.value_dimension;
                if (channel.interpolation == 2 &&
                    channel.values.size() < expected * 3) {
                    // CUBICSPLINE 数据不完整时退化为 LINEAR
                    channel.interpolation = 0;
                }
                if (channel.interpolation != 2 && channel.values.size() < expected) {
                    channel.values.resize(expected, 0.0f);
                }

                clip.channels.push_back(std::move(channel));
            }

            if (!clip.channels.empty()) {
                skeleton.animations.push_back(std::move(clip));
            }
        }
    }

    bool buildSkeletonFromScene(const SceneData& scene, int32_t skin_index,
                                SkeletonComponent& out_skeleton) {
        out_skeleton = SkeletonComponent{};

        if (skin_index < 0 || skin_index >= static_cast<int32_t>(scene.skins.size())) {
            return false;
        }

        const SkeletonData& skin = scene.skins[static_cast<size_t>(skin_index)];
        if (skin.joints.empty()) {
            return false;
        }

        const float import_scale =
            (scene.import_scale > 1e-6f) ? scene.import_scale : 1.0f;

        // 1. 计算所有 glTF 节点的世界矩阵 (场景根空间, 未做 import_scale 归一化)
        std::vector<glm::mat4> node_world(scene.nodes.size(), glm::mat4(1.0f));
        std::vector<char>      node_visited(scene.nodes.size(), 0);

        std::function<void(int, const glm::mat4&)> visit =
            [&](int node_index, const glm::mat4& parent_world) {
                if (node_index < 0 || node_index >= static_cast<int>(scene.nodes.size())) {
                    return;
                }
                const SceneData::Node& node = scene.nodes[static_cast<size_t>(node_index)];
                const glm::mat4        world = parent_world * node.local_transform;
                node_world[static_cast<size_t>(node_index)]   = world;
                node_visited[static_cast<size_t>(node_index)] = 1;
                for (int child : node.children) {
                    visit(child, world);
                }
            };

        if (!scene.root_nodes.empty()) {
            for (int root : scene.root_nodes) {
                visit(root, glm::mat4(1.0f));
            }
        } else {
            // 没有显式根列表: 从没有父节点的节点开始兜底遍历
            std::vector<char> has_parent(scene.nodes.size(), 0);
            for (const SceneData::Node& node : scene.nodes) {
                for (int child : node.children) {
                    if (child >= 0 && child < static_cast<int>(has_parent.size())) {
                        has_parent[static_cast<size_t>(child)] = 1;
                    }
                }
            }
            for (int i = 0; i < static_cast<int>(scene.nodes.size()); ++i) {
                if (!has_parent[static_cast<size_t>(i)]) {
                    visit(i, glm::mat4(1.0f));
                }
            }
        }

        // 2. 关节世界矩阵: 统一除以 import_scale (与蒙皮网格顶点空间一致)
        const glm::mat4 normalize =
            glm::scale(glm::mat4(1.0f), glm::vec3(1.0f / import_scale));

        const size_t joint_count = skin.joints.size();
        std::vector<glm::mat4> joint_world(joint_count, glm::mat4(1.0f));
        for (size_t j = 0; j < joint_count; ++j) {
            const int32_t node_index = skin.joints[j].node_index;
            if (node_index >= 0 && node_index < static_cast<int>(scene.nodes.size()) &&
                node_visited[static_cast<size_t>(node_index)]) {
                joint_world[j] = normalize * node_world[static_cast<size_t>(node_index)];
            }
        }

        out_skeleton.name         = skin.name.empty() ? "Skeleton" : skin.name;
        out_skeleton.skin_index   = skin_index;
        out_skeleton.import_scale = import_scale;
        out_skeleton.joints.resize(joint_count);

        for (size_t j = 0; j < joint_count; ++j) {
            // src 是 glTF 解析出的 SkeletonData::joints 元素 (render_type.h 的 SkeletonJoint)
            const auto&         src = skin.joints[j];
            SkeletonPoseJoint   dst;

            if (src.node_index >= 0 &&
                src.node_index < static_cast<int>(scene.nodes.size())) {
                dst.name = scene.nodes[static_cast<size_t>(src.node_index)].name;
            }
            if (dst.name.empty()) {
                dst.name = "Joint_" + std::to_string(j);
            }

            dst.parent = src.parent_joint;

            // 局部矩阵 = 父关节世界^-1 * 本关节世界; 根关节直接使用世界矩阵
            // (包含场景根上的 Z-up / 骨架根节点变换)
            glm::mat4 local = joint_world[j];
            if (src.parent_joint >= 0 &&
                src.parent_joint < static_cast<int32_t>(joint_count)) {
                local = glm::inverse(joint_world[static_cast<size_t>(src.parent_joint)]) *
                        joint_world[j];
            }

            decomposeJointLocalMatrix(local, dst.bind_translation, dst.bind_rotation_degrees,
                                      dst.bind_scale);

            dst.local_translation      = dst.bind_translation;
            dst.local_rotation_degrees = dst.bind_rotation_degrees;
            dst.local_scale            = dst.bind_scale;

            dst.inverse_bind_matrix = src.inverse_bind_matrix;
            out_skeleton.joints[j]  = std::move(dst);
        }

        if (joint_count > k_max_skeleton_joints) {
            LOG_WARN("skeleton '{}' has {} joints, GPU skinning supports at most {} per draw; "
                     "extra joints will be clamped to joint 0",
                     out_skeleton.name, joint_count, k_max_skeleton_joints);
        }

        buildSkeletonAnimationsFromScene(scene, skin_index, out_skeleton);

        updateSkeletonPose(out_skeleton);

        // 有动画片段时自动播放默认片段 (例如怪兽 Walk1 / 人物走路循环)
        if (!out_skeleton.animations.empty()) {
            const int32_t default_clip = pickDefaultAnimation(out_skeleton);
            if (default_clip >= 0) {
                playSkeletonAnimation(out_skeleton, default_clip, true);
            }
        }
        return true;
    }

}  // namespace Coconut

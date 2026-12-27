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
#include "runtime/function/render/render_type.h"

namespace Coconut {

    namespace {

        // CUBICSPLINE 每个关键帧按 (in-tangent, value, out-tangent) 存储三组
        size_t animationValueBase(const SkeletonAnimationChannel& channel, size_t key,
                                  size_t dim) {
            return channel.interpolation == 2 ? (key * 3 + 1) * dim : key * dim;
        }

        size_t animationTangentBase(const SkeletonAnimationChannel& channel, size_t key,
                                    size_t dim, bool out_tangent) {
            return (key * 3 + (out_tangent ? 2 : 0)) * dim;
        }

        // 找到 time 所在的区间 [i0, i1] 与插值参数 u; 落在边界时 i0 == i1 == 端点
        struct KeySpan {
            size_t i0{0};
            size_t i1{0};
            float  u{0.0f};
            float  dt{0.0f};
            bool   at_edge{true};
        };

        KeySpan findKeySpan(const std::vector<float>& times, float time) {
            KeySpan span;
            if (times.empty()) {
                return span;
            }
            if (time <= times.front()) {
                span.i0 = span.i1 = 0;
                span.at_edge = true;
                return span;
            }
            if (time >= times.back()) {
                span.i0 = span.i1 = times.size() - 1;
                span.at_edge = true;
                return span;
            }
            const auto it = std::upper_bound(times.begin(), times.end(), time);
            const size_t i1 = static_cast<size_t>(it - times.begin());
            const size_t i0 = i1 > 0 ? i1 - 1 : 0;
            span.i0 = i0;
            span.i1 = i1;
            span.dt = times[i1] - times[i0];
            span.u  = span.dt > 1e-8f ? (time - times[i0]) / span.dt : 0.0f;
            span.at_edge = false;
            return span;
        }

        void fetchChannelFloats(const SkeletonAnimationChannel& channel, size_t base,
                                size_t dim, float* out) {
            for (size_t c = 0; c < dim; ++c) {
                const size_t index = base + c;
                out[c] = index < channel.values.size() ? channel.values[index] : 0.0f;
            }
        }

        // 采样平移/缩放 (vec3): LINEAR/STEP/CUBICSPLINE
        void evaluateVec3Channel(const SkeletonAnimationChannel& channel, float time,
                                 float out[3]) {
            const size_t dim = 3;
            if (channel.times.empty() || channel.values.empty()) {
                out[0] = out[1] = out[2] = 0.0f;
                return;
            }
            const KeySpan span = findKeySpan(channel.times, time);
            float v0[3];
            fetchChannelFloats(channel,
                               animationValueBase(channel, span.i0, dim), dim, v0);
            if (span.at_edge || channel.interpolation == 1) {
                out[0] = v0[0];
                out[1] = v0[1];
                out[2] = v0[2];
                return;
            }
            float v1[3];
            fetchChannelFloats(channel,
                               animationValueBase(channel, span.i1, dim), dim, v1);
            if (channel.interpolation == 2 &&
                channel.values.size() >= channel.times.size() * 3 * dim) {
                float b0[3];
                float a1[3];
                fetchChannelFloats(channel,
                                   animationTangentBase(channel, span.i0, dim, true), dim, b0);
                fetchChannelFloats(channel,
                                   animationTangentBase(channel, span.i1, dim, false), dim, a1);
                const float u  = span.u;
                const float u2 = u * u;
                const float u3 = u2 * u;
                const float h00 = 2.0f * u3 - 3.0f * u2 + 1.0f;
                const float h10 = u3 - 2.0f * u2 + u;
                const float h01 = -2.0f * u3 + 3.0f * u2;
                const float h11 = u3 - u2;
                for (size_t c = 0; c < dim; ++c) {
                    out[c] = h00 * v0[c] + h10 * span.dt * b0[c] + h01 * v1[c] +
                             h11 * span.dt * a1[c];
                }
                return;
            }
            for (size_t c = 0; c < dim; ++c) {
                out[c] = v0[c] * (1.0f - span.u) + v1[c] * span.u;
            }
        }

        glm::quat fetchQuat(const SkeletonAnimationChannel& channel, size_t base) {
            float q[4];
            fetchChannelFloats(channel, base, 4, q);
            glm::quat value(q[3], q[0], q[1], q[2]);  // glTF 存 xyzw
            const float len = glm::length(value);
            return len > 1e-8f ? value / len : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        }

        // 采样旋转 (quat): LINEAR 用 slerp, CUBICSPLINE 用 Hermite 后归一化
        glm::quat evaluateQuatChannel(const SkeletonAnimationChannel& channel, float time) {
            if (channel.times.empty() || channel.values.empty()) {
                return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            }
            const size_t dim = 4;
            const KeySpan span = findKeySpan(channel.times, time);
            const glm::quat q0 =
                fetchQuat(channel, animationValueBase(channel, span.i0, dim));
            if (span.at_edge || channel.interpolation == 1) {
                return q0;
            }
            glm::quat q1 = fetchQuat(channel, animationValueBase(channel, span.i1, dim));

            if (channel.interpolation == 2 &&
                channel.values.size() >= channel.times.size() * 3 * dim) {
                float b0[4];
                float a1[4];
                fetchChannelFloats(channel,
                                   animationTangentBase(channel, span.i0, dim, true), dim, b0);
                fetchChannelFloats(channel,
                                   animationTangentBase(channel, span.i1, dim, false), dim, a1);
                const float u  = span.u;
                const float u2 = u * u;
                const float u3 = u2 * u;
                const float h00 = 2.0f * u3 - 3.0f * u2 + 1.0f;
                const float h10 = u3 - 2.0f * u2 + u;
                const float h01 = -2.0f * u3 + 3.0f * u2;
                const float h11 = u3 - u2;
                const float q0v[4] = {q0.x, q0.y, q0.z, q0.w};
                const float q1v[4] = {q1.x, q1.y, q1.z, q1.w};
                glm::quat result;
                float out[4];
                for (size_t c = 0; c < 4; ++c) {
                    out[c] = h00 * q0v[c] + h10 * span.dt * b0[c] + h01 * q1v[c] +
                             h11 * span.dt * a1[c];
                }
                result = glm::quat(out[3], out[0], out[1], out[2]);
                const float len = glm::length(result);
                return len > 1e-8f ? result / len : q0;
            }

            if (glm::dot(q0, q1) < 0.0f) {
                q1 = -q1;
            }
            return glm::slerp(q0, q1, span.u);
        }

        // 默认片段: 尽量挑一个直观的循环动作 (行走 / 舞蹈 / 咆哮 / 待机), 否则第一个
        int32_t pickDefaultAnimation(const SkeletonComponent& skeleton) {
            if (skeleton.animations.empty()) {
                return -1;
            }
            static const char* k_preferred[] = {"walk1", "walk", "dance", "roar", "idle"};
            for (const char* key : k_preferred) {
                for (size_t i = 0; i < skeleton.animations.size(); ++i) {
                    std::string name = skeleton.animations[i].name;
                    std::transform(name.begin(), name.end(), name.begin(),
                                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                    if (name.find(key) != std::string::npos) {
                        return static_cast<int32_t>(i);
                    }
                }
            }
            return 0;
        }

    }  // namespace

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

    void applySkeletonAnimationAt(SkeletonComponent& skeleton, float time) {
        if (skeleton.animations.empty() || skeleton.current_animation < 0 ||
            skeleton.current_animation >=
                static_cast<int32_t>(skeleton.animations.size())) {
            return;
        }

        const SkeletonAnimationClip& clip =
            skeleton.animations[static_cast<size_t>(skeleton.current_animation)];
        if (time < 0.0f) {
            time = 0.0f;
        }

        // 未在动画中出现的关节保持绑定姿态, 避免残留上一次采样值
        for (SkeletonPoseJoint& joint : skeleton.joints) {
            joint.local_translation      = joint.bind_translation;
            joint.local_rotation_degrees = joint.bind_rotation_degrees;
            joint.local_scale            = joint.bind_scale;
        }

        for (const SkeletonAnimationChannel& channel : clip.channels) {
            if (channel.joint_index < 0 ||
                channel.joint_index >= static_cast<int32_t>(skeleton.joints.size())) {
                continue;
            }
            SkeletonPoseJoint& joint =
                skeleton.joints[static_cast<size_t>(channel.joint_index)];

            if (channel.path == 1) {
                const glm::quat q = evaluateQuatChannel(channel, time);
                // glm::mat4_cast(q) -> decomposeJointLocalMatrix: 与
                // composeJointLocalMatrix 的 R = Rz * Ry * Rx 约定一致
                glm::vec3 tmp_translation;
                glm::vec3 rotation_degrees;
                glm::vec3 tmp_scale;
                decomposeJointLocalMatrix(glm::mat4_cast(q), tmp_translation,
                                          rotation_degrees, tmp_scale);
                joint.local_rotation_degrees = rotation_degrees;
            } else {
                float value[3] = {0.0f, 0.0f, 1.0f};
                evaluateVec3Channel(channel, time, value);
                if (channel.path == 0) {
                    joint.local_translation = glm::vec3(value[0], value[1], value[2]);
                } else if (channel.path == 2) {
                    joint.local_scale = glm::vec3(value[0], value[1], value[2]);
                }
            }
        }

        updateSkeletonPose(skeleton);
    }

    bool playSkeletonAnimation(SkeletonComponent& skeleton, int32_t clip_index, bool loop) {
        if (clip_index < 0 ||
            clip_index >= static_cast<int32_t>(skeleton.animations.size())) {
            return false;
        }
        skeleton.current_animation = clip_index;
        skeleton.current_time      = 0.0f;
        skeleton.loop              = loop;
        skeleton.playing           = true;
        if (std::abs(skeleton.playback_speed) < 1e-4f) {
            skeleton.playback_speed = 1.0f;
        }
        applySkeletonAnimationAt(skeleton, 0.0f);
        return true;
    }

    void updateSkeletonAnimation(SkeletonComponent& skeleton, float delta_time) {
        if (skeleton.current_animation < 0 ||
            skeleton.current_animation >=
                static_cast<int32_t>(skeleton.animations.size())) {
            return;
        }
        if (!skeleton.playing) {
            return;
        }

        const SkeletonAnimationClip& clip =
            skeleton.animations[static_cast<size_t>(skeleton.current_animation)];
        const float duration = clip.duration > 1e-5f ? clip.duration : 0.0f;

        skeleton.current_time += delta_time * skeleton.playback_speed;
        if (duration > 0.0f) {
            if (skeleton.loop) {
                skeleton.current_time = std::fmod(skeleton.current_time, duration);
                if (skeleton.current_time < 0.0f) {
                    skeleton.current_time += duration;
                }
            } else if (skeleton.current_time >= duration) {
                skeleton.current_time = duration;
                skeleton.playing      = false;
            } else if (skeleton.current_time < 0.0f) {
                skeleton.current_time = 0.0f;
            }
        } else {
            skeleton.current_time = 0.0f;
        }

        applySkeletonAnimationAt(skeleton, skeleton.current_time);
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

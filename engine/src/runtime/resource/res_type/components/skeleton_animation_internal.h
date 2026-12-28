//
// skeleton_animation_internal.h: 骨骼动画采样内部工具 (不对外暴露)
//
// 供 skeleton_component.cpp (构建/默认片段选择) 与 skeleton_animation.cpp
// (播放/采样) 共享的关键帧插值辅助函数。
//

#pragma once

#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "runtime/resource/res_type/components/skeleton_component.h"

namespace Coconut {
    namespace skeleton_detail {

        // CUBICSPLINE 每个关键帧按 (in-tangent, value, out-tangent) 存储三组
        inline size_t animationValueBase(const SkeletonAnimationChannel& channel, size_t key,
                                  size_t dim) {
            return channel.interpolation == 2 ? (key * 3 + 1) * dim : key * dim;
        }

        inline size_t animationTangentBase(const SkeletonAnimationChannel& channel, size_t key,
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

        inline KeySpan findKeySpan(const std::vector<float>& times, float time) {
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

        inline void fetchChannelFloats(const SkeletonAnimationChannel& channel, size_t base,
                                size_t dim, float* out) {
            for (size_t c = 0; c < dim; ++c) {
                const size_t index = base + c;
                out[c] = index < channel.values.size() ? channel.values[index] : 0.0f;
            }
        }

        // 采样平移/缩放 (vec3): LINEAR/STEP/CUBICSPLINE
        inline void evaluateVec3Channel(const SkeletonAnimationChannel& channel, float time,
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

        inline glm::quat fetchQuat(const SkeletonAnimationChannel& channel, size_t base) {
            float q[4];
            fetchChannelFloats(channel, base, 4, q);
            glm::quat value(q[3], q[0], q[1], q[2]);  // glTF 存 xyzw
            const float len = glm::length(value);
            return len > 1e-8f ? value / len : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        }

        // 采样旋转 (quat): LINEAR 用 slerp, CUBICSPLINE 用 Hermite 后归一化
        inline glm::quat evaluateQuatChannel(const SkeletonAnimationChannel& channel, float time) {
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
        inline int32_t pickDefaultAnimation(const SkeletonComponent& skeleton) {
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

    }  // namespace skeleton_detail

}  // namespace Coconut

//
// skeleton_animation.cpp: 骨骼动画片段采样与播放
//

#include "runtime/resource/res_type/components/skeleton_component.h"
#include "runtime/resource/res_type/components/skeleton_animation_internal.h"

#include <algorithm>
#include <cmath>

#include "runtime/core/base/macro.h"

namespace Coconut {
    using namespace skeleton_detail;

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

}  // namespace Coconut

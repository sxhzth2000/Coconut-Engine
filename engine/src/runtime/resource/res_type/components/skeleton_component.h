//
// 骨骼组件 (GPU 蒙皮 / 可编辑局部姿态)
//
// 挂在带蒙皮网格的模型实体上。joints 按 glTF skin.joints 顺序保存:
//   - parent            : 父关节在本数组中的下标 (-1 = 根)
//   - bind_*            : 绑定姿态局部 TRS (Reset 回绑定姿态用)
//   - local_*           : 当前局部姿态 TRS, Inspector 里可直接编辑;
//                         每帧按层级相乘得到 world_matrix, 再乘逆绑定矩阵得到 skin_matrix
//   - inverse_bind_matrix: glTF skin.inverseBindMatrices
//
// world_matrix / skin_matrix 是每帧重算的运行时缓存, 不参与序列化。
//

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "component_common.h"

namespace Coconut {

    // ---------------------------------------------------------------------
    // 骨骼动画 (glTF animation -> 关节局部 TRS 轨道)
    // ---------------------------------------------------------------------
    struct SkeletonAnimationChannel {
        // 目标关节在 SkeletonComponent::joints 中的下标
        int32_t joint_index{-1};
        // 0 = translation, 1 = rotation (quat xyzw), 2 = scale
        uint8_t path{0};
        // 0 = LINEAR, 1 = STEP, 2 = CUBICSPLINE
        uint8_t interpolation{0};

        std::vector<float> times;  // 关键帧时间 (秒)
        uint32_t value_dimension{3};
        // LINEAR/STEP: keyframe_count * dimension
        // CUBICSPLINE: keyframe_count * 3 * dimension (in-tangent, value, out-tangent)
        std::vector<float> values;
    };

    struct SkeletonAnimationClip {
        std::string name;
        float duration{0.0f};
        std::vector<SkeletonAnimationChannel> channels;
    };

    struct SkeletonPoseJoint {
        std::string name;
        // 父关节在 joints 数组中的下标, -1 = 根关节
        int32_t parent{-1};

        // ---- 绑定姿态 (局部空间) ----
        glm::vec3 bind_translation{0.0f};
        // 欧拉角 (度), 旋转顺序 R = Rz * Ry * Rx
        glm::vec3 bind_rotation_degrees{0.0f};
        glm::vec3 bind_scale{1.0f};

        // ---- 当前局部姿态 (UI 可编辑) ----
        glm::vec3 local_translation{0.0f};
        glm::vec3 local_rotation_degrees{0.0f};
        glm::vec3 local_scale{1.0f};

        // 逆绑定矩阵 (模型/根空间)
        glm::mat4 inverse_bind_matrix{1.0f};

        // ---- 运行时缓存 (不序列化) ----
        // 关节在骨骼根空间中的世界矩阵
        glm::mat4 world_matrix{1.0f};
        // 蒙皮矩阵 = world_matrix * inverse_bind_matrix
        glm::mat4 skin_matrix{1.0f};
    };

    struct SkeletonComponent {
        std::string name;
        // 来源 glTF skin 下标
        int32_t skin_index{0};
        // 导入时归一化掉的缩放 (与网格/顶点空间保持同一单位)
        float import_scale{1.0f};
        std::vector<SkeletonPoseJoint> joints;

        // ---- 骨骼动画 ----
        std::vector<SkeletonAnimationClip> animations;
        int32_t current_animation{-1};  // 当前片段下标, -1 = 不播放
        float   current_time{0.0f};     // 当前片段时间 (秒)
        float   playback_speed{1.0f};
        bool    playing{false};
        bool    loop{true};
    };

    struct SceneData;

    // 由欧拉角(度)/平移/缩放组合局部矩阵: T * (Rz * Ry * Rx) * S
    glm::mat4 composeJointLocalMatrix(const glm::vec3& translation,
                                      const glm::vec3& rotation_degrees,
                                      const glm::vec3& scale);

    // 从局部矩阵分解出 T / 欧拉角(度) / S (composeJointLocalMatrix 的逆运算)
    void decomposeJointLocalMatrix(const glm::mat4& matrix,
                                   glm::vec3& out_translation,
                                   glm::vec3& out_rotation_degrees,
                                   glm::vec3& out_scale);

    // 重算所有关节的 world_matrix / skin_matrix (局部姿态 -> 层级相乘 -> 乘 IBM)
    void updateSkeletonPose(SkeletonComponent& skeleton);

    // 把关节局部姿态恢复为绑定姿态 (同时停止动画播放)
    void resetSkeletonToBindPose(SkeletonComponent& skeleton);

    // 只从 glTF 场景的 animations 构建动画片段列表 (不改动关节姿态)。
    // 非关节节点的轨道会被忽略。
    void buildSkeletonAnimationsFromScene(const SceneData& scene, int32_t skin_index,
                                          SkeletonComponent& skeleton);

    // 把当前片段在 time 时刻采样到关节 local TRS, 并重算蒙皮矩阵。
    void applySkeletonAnimationAt(SkeletonComponent& skeleton, float time);

    // 选中动画片段并从 0 时刻开始播放; clip_index 无效返回 false。
    bool playSkeletonAnimation(SkeletonComponent& skeleton, int32_t clip_index,
                               bool loop = true);

    // 推进当前动画 (delta_time 秒) 并应用姿态。
    // 未在播放或片段无效时不改变关节姿态。
    void updateSkeletonAnimation(SkeletonComponent& skeleton, float delta_time);

    // 从 glTF 解析结果构建 SkeletonComponent。
    // skin_index 无效或该 skin 没有关节时返回 false。
    bool buildSkeletonFromScene(const SceneData& scene, int32_t skin_index,
                                SkeletonComponent& out_skeleton);

}  // namespace Coconut

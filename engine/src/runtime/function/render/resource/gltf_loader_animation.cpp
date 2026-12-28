//
// gltf_loader_animation.cpp: glTF 动画轨道 (AnimationClip) 与骨骼 (skin) 解析
//

#include "runtime/function/render/resource/gltf_loader_internal.h"
#include "runtime/function/render/resource/gltf_loader_utils.h"

#include <map>
#include <vector>

#include "runtime/core/base/macro.h"

namespace Coconut {
    namespace gltf_loader {

        void loadGltfAnimations(const tinygltf::Model& model, SceneData& scene) {
        for (const tinygltf::Animation& gltf_animation : model.animations) {
            AnimationClip clip;
            clip.name = gltf_animation.name;

            for (const tinygltf::AnimationChannel& gltf_channel : gltf_animation.channels) {
                // 只处理节点属性轨道 (T/R/S), Morph 权重暂不支持
                if (gltf_channel.target_node < 0) {
                    continue;
                }

                if (gltf_channel.target_path != "translation" &&
                    gltf_channel.target_path != "rotation" &&
                    gltf_channel.target_path != "scale") {
                    continue;
                }

                if (gltf_channel.sampler < 0 ||
                    gltf_channel.sampler >= static_cast<int>(gltf_animation.samplers.size())) {
                    continue;
                }

                const tinygltf::AnimationSampler& sampler =
                    gltf_animation.samplers[gltf_channel.sampler];

                AnimationChannel channel;
                channel.target_node = gltf_channel.target_node;
                if (sampler.interpolation == "STEP") {
                    channel.interpolation = 1;
                } else if (sampler.interpolation == "CUBICSPLINE") {
                    channel.interpolation = 2;
                } else {
                    channel.interpolation = 0;
                }

                if (gltf_channel.target_path == "translation") {
                    channel.path            = AnimationChannel::Path::Translation;
                    channel.value_dimension = 3;
                } else if (gltf_channel.target_path == "rotation") {
                    channel.path            = AnimationChannel::Path::Rotation;
                    channel.value_dimension = 4;
                } else {
                    channel.path            = AnimationChannel::Path::Scale;
                    channel.value_dimension = 3;
                }

                // 时间轴
                if (sampler.input >= 0 &&
                    sampler.input < static_cast<int>(model.accessors.size())) {
                    const tinygltf::Accessor& time_accessor = model.accessors[sampler.input];
                    const AccessorView        time_view =
                        getAccessorView(model, sampler.input, sizeof(float));

                    if (time_view.valid) {
                        channel.times.resize(time_accessor.count);
                        for (size_t i = 0; i < time_accessor.count; ++i) {
                            const float* value =
                                reinterpret_cast<const float*>(time_view.data + i * time_view.stride);
                            channel.times[i] = value[0];

                            if (value[0] > clip.duration) {
                                clip.duration = value[0];
                            }
                        }
                    }
                }

                // 采样值
                if (sampler.output >= 0 &&
                    sampler.output < static_cast<int>(model.accessors.size())) {
                    const tinygltf::Accessor& value_accessor = model.accessors[sampler.output];
                    const size_t component_size = sizeof(float) * channel.value_dimension;
                    const AccessorView value_view =
                        getAccessorView(model, sampler.output, component_size);

                    if (value_view.valid) {
                        const size_t float_count =
                            value_accessor.count * channel.value_dimension;
                        channel.values.resize(float_count);

                        for (size_t i = 0; i < value_accessor.count; ++i) {
                            const float* value = reinterpret_cast<const float*>(
                                value_view.data + i * value_view.stride);
                            for (uint32_t c = 0; c < channel.value_dimension; ++c) {
                                channel.values[i * channel.value_dimension + c] = value[c];
                            }
                        }
                    }
                }

                if (!channel.times.empty() && !channel.values.empty()) {
                    clip.channels.push_back(std::move(channel));
                }
            }

            if (!clip.channels.empty()) {
                scene.animations.push_back(std::move(clip));
            }
        }

        }

        void loadGltfSkins(const tinygltf::Model& model, SceneData& scene) {
        for (const tinygltf::Skin& gltf_skin : model.skins) {
            SkeletonData skeleton;
            skeleton.name = gltf_skin.name;

            // 关节顺序必须与 glTF joints 数组一致
            // (顶点属性 joint_index 就是该数组的下标)
            skeleton.joints.resize(gltf_skin.joints.size());

            // 建立 node_index -> joint_index 的反查表, 用于计算 parent_joint
            std::map<int, int32_t> node_to_joint;
            for (size_t j = 0; j < gltf_skin.joints.size(); ++j) {
                node_to_joint[gltf_skin.joints[j]] = static_cast<int32_t>(j);
            }

            for (size_t j = 0; j < gltf_skin.joints.size(); ++j) {
                SkeletonJoint joint;
                joint.node_index = gltf_skin.joints[j];

                // 逆绑定矩阵来自 inverseBindMatrices accessor
                if (gltf_skin.inverseBindMatrices >= 0 &&
                    gltf_skin.inverseBindMatrices < static_cast<int>(model.accessors.size())) {
                    const tinygltf::Accessor& ib_accessor =
                        model.accessors[gltf_skin.inverseBindMatrices];
                    const AccessorView ib_view =
                        getAccessorView(model, gltf_skin.inverseBindMatrices, sizeof(float) * 16);

                    if (ib_view.valid && j < ib_accessor.count) {
                        const float* matrix =
                            reinterpret_cast<const float*>(ib_view.data + j * ib_view.stride);
                        // glTF 的矩阵是列主序, glm 也是列主序, 直接 memcpy
                        std::memcpy(&joint.inverse_bind_matrix[0][0], matrix,
                                    sizeof(float) * 16);
                    }
                }

                // 计算父关节: 在 glTF 节点树中找到该关节节点的父节点
                joint.parent_joint = -1;
                for (size_t parent_index = 0; parent_index < model.nodes.size(); ++parent_index) {
                    const tinygltf::Node& parent_node = model.nodes[parent_index];
                    for (int child : parent_node.children) {
                        if (child == joint.node_index) {
                            const auto it = node_to_joint.find(static_cast<int>(parent_index));
                            if (it != node_to_joint.end()) {
                                joint.parent_joint = it->second;
                            }
                            break;
                        }
                    }
                    if (joint.parent_joint >= 0) {
                        break;
                    }
                }

                skeleton.joints[j] = std::move(joint);
            }

            scene.skins.push_back(std::move(skeleton));
        }

        }

    }  // namespace gltf_loader
}  // namespace Coconut

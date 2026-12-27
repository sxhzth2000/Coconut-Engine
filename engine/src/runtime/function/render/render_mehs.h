//
// Created by tanhao on 2026/7/21.
//

#pragma once

#include <array>
#include <cstddef>

#include <glm/glm.hpp>
#include <vulkan/vulkan.hpp>

namespace Coconut {

    // -------------------------------------------------------------------------
    // GPU 端顶点布局
    //
    // glTF 的顶点是交错存放的 (position/normal/uv/tangent), 上传前会被拆成 3 个
    // 独立的顶点流. 这样做的好处是每个 binding 的 stride 都是 16 字节, 并且与
    // shader 中的 R32G32B32A32 属性一一对应 (vec3 只读取前 3 个分量).
    // -------------------------------------------------------------------------
    struct MeshVertexPosition
    {
        glm::vec4 position{0.0f, 0.0f, 0.0f, 1.0f};
    };

    struct MeshVertexNormalTangent
    {
        glm::vec4 normal{0.0f, 0.0f, 1.0f, 0.0f};
        glm::vec4 tangent{1.0f, 0.0f, 0.0f, 0.0f};
    };

    struct MeshVertexUV
    {
        glm::vec4 texcoord{0.0f, 0.0f, 0.0f, 0.0f};
    };

    // 蒙皮顶点流: 4 个关节下标 + 4 个权重 (float 存储, 非蒙皮顶点全 0)
    struct MeshVertexSkin
    {
        glm::vec4 joints{0.0f, 0.0f, 0.0f, 0.0f};
        glm::vec4 weights{0.0f, 0.0f, 0.0f, 0.0f};
    };

    struct MeshVertex
    {
        static constexpr uint32_t binding_count = 4;
        static constexpr uint32_t attribute_count = 6;

        static std::array<vk::VertexInputBindingDescription, binding_count> getBindingDescriptions()
        {
            std::array<vk::VertexInputBindingDescription, binding_count> binding_descriptions{};

            // binding 0: position
            binding_descriptions[0].binding = 0;
            binding_descriptions[0].stride = sizeof(MeshVertexPosition);
            binding_descriptions[0].inputRate = vk::VertexInputRate::eVertex;

            // binding 1: normal + tangent
            binding_descriptions[1].binding = 1;
            binding_descriptions[1].stride = sizeof(MeshVertexNormalTangent);
            binding_descriptions[1].inputRate = vk::VertexInputRate::eVertex;

            // binding 2: uv
            binding_descriptions[2].binding = 2;
            binding_descriptions[2].stride = sizeof(MeshVertexUV);
            binding_descriptions[2].inputRate = vk::VertexInputRate::eVertex;

            // binding 3: skin (joint indices + weights)
            binding_descriptions[3].binding = 3;
            binding_descriptions[3].stride = sizeof(MeshVertexSkin);
            binding_descriptions[3].inputRate = vk::VertexInputRate::eVertex;

            return binding_descriptions;
        }

        static std::array<vk::VertexInputAttributeDescription, attribute_count> getAttributeDescriptions()
        {
            std::array<vk::VertexInputAttributeDescription, attribute_count> attribute_descriptions{};

            // location 0: position
            attribute_descriptions[0].binding = 0;
            attribute_descriptions[0].location = 0;
            attribute_descriptions[0].format = vk::Format::eR32G32B32A32Sfloat;
            attribute_descriptions[0].offset = offsetof(MeshVertexPosition, position);

            // location 1: normal
            attribute_descriptions[1].binding = 1;
            attribute_descriptions[1].location = 1;
            attribute_descriptions[1].format = vk::Format::eR32G32B32A32Sfloat;
            attribute_descriptions[1].offset = offsetof(MeshVertexNormalTangent, normal);

            // location 2: tangent
            attribute_descriptions[2].binding = 1;
            attribute_descriptions[2].location = 2;
            attribute_descriptions[2].format = vk::Format::eR32G32B32A32Sfloat;
            attribute_descriptions[2].offset = offsetof(MeshVertexNormalTangent, tangent);

            // location 3: texcoord
            attribute_descriptions[3].binding = 2;
            attribute_descriptions[3].location = 3;
            attribute_descriptions[3].format = vk::Format::eR32G32B32A32Sfloat;
            attribute_descriptions[3].offset = offsetof(MeshVertexUV, texcoord);

            // location 4: joint indices (float4, 表示 0..63 的关节下标)
            attribute_descriptions[4].binding = 3;
            attribute_descriptions[4].location = 4;
            attribute_descriptions[4].format = vk::Format::eR32G32B32A32Sfloat;
            attribute_descriptions[4].offset = offsetof(MeshVertexSkin, joints);

            // location 5: skin weights
            attribute_descriptions[5].binding = 3;
            attribute_descriptions[5].location = 5;
            attribute_descriptions[5].format = vk::Format::eR32G32B32A32Sfloat;
            attribute_descriptions[5].offset = offsetof(MeshVertexSkin, weights);

            return attribute_descriptions;
        }
    };

}  // namespace Coconut

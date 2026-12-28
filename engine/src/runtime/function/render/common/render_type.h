#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include <vulkan/vulkan.hpp>

#include <stb_image.h>


namespace Coconut {

    // 单次 draw call 最多上传的骨骼数 (GPU 端 bone_matrices 数组长度),
    // 必须与 render_common.h 的 k_max_bones_per_draw 和 mesh.vert 保持一致。
    constexpr uint32_t k_max_skeleton_joints = 64;

    // 顶点数据结构 (CPU 端, 加载后会被拆分成多个 GPU 顶点流)
    struct MeshVertexData {
        glm::vec3 position;
        glm::vec3 normal;
        glm::vec2 uv;
        glm::vec3 tangent;
        // 蒙皮: 4 个关节下标 (glTF skin.joints 数组的下标) + 4 个权重。
        // 无蒙皮顶点保持 0 (weights 全 0 时 shader 跳过蒙皮变换)。
        glm::vec4 joint_indices{0.0f};
        glm::vec4 weights{0.0f};
    };


    // 静态网格数据
    struct StaticMeshData {
        std::shared_ptr<std::vector<MeshVertexData>> m_vertex_buffer_data;
        std::shared_ptr<std::vector<uint32_t>>       m_index_buffer_data;

        // 子网格信息（用于多材质 / 多 draw call）
        struct SubMesh {
            uint32_t index_start;
            uint32_t index_count;
            int32_t  material_index;  // -1 表示无材质
            glm::mat4 model_matrix{1.0f};  // 该 primitive 所属节点在世界空间中的变换
        };
        std::vector<SubMesh> m_submeshes;

        // 可选：节点变换
        glm::mat4 m_local_transform = glm::mat4(1.0f);

        // 蒙皮网格所属 skin 下标 (-1 = 非蒙皮网格)。
        // 蒙皮网格按 glTF 规范忽略网格节点自身变换, 顶点保持网格局部坐标,
        // 由 SkeletonComponent 的 skin_matrix 完成绑定空间 -> 模型空间变换。
        int32_t skin_index = -1;
    };


    // 纹理数据
    struct TextureData {
        unsigned char* m_pixels = nullptr;
        int            m_width = 0;
        int            m_height = 0;
        int            m_mip_levels = 1;
        int            m_channels = 4;  // 添加通道数信息
        // true: 图像数据是 sRGB 编码的 (base color / emissive)
        // false: 线性数据 (normal / metallic-roughness / occlusion)
        bool           m_is_srgb = false;
        // 源文件是否真的带 alpha 通道。
        // 注意: 解码时统一要求 4 通道, 因此 m_pixels 永远有 alpha,
        // 但对 JPEG 这类无 alpha 的格式, 该 alpha 是 255 占位值。
        // BLEND 材质必须靠这个标志判断 alpha 是否可信。
        bool           m_has_alpha = false;
        std::string    m_name;

        ~TextureData() {
            if (m_pixels) {
                stbi_image_free(m_pixels);
                m_pixels = nullptr;
            }
        }

        // 禁止拷贝，允许移动
        TextureData() = default;
        TextureData(const TextureData&) = delete;
        TextureData& operator=(const TextureData&) = delete;
        TextureData(TextureData&& other) noexcept
            : m_pixels(other.m_pixels)
            , m_width(other.m_width)
            , m_height(other.m_height)
            , m_mip_levels(other.m_mip_levels)
            , m_channels(other.m_channels)
            , m_is_srgb(other.m_is_srgb)
            , m_has_alpha(other.m_has_alpha)
            , m_name(std::move(other.m_name)) {
            other.m_pixels = nullptr;
            other.m_width = 0;
            other.m_height = 0;
            other.m_mip_levels = 1;
            other.m_channels = 0;
            other.m_is_srgb = false;
            other.m_has_alpha = false;
        }
        TextureData& operator=(TextureData&& other) noexcept {
            if (this != &other) {
                if (m_pixels) {
                    stbi_image_free(m_pixels);
                }
                m_pixels = other.m_pixels;
                m_width = other.m_width;
                m_height = other.m_height;
                m_mip_levels = other.m_mip_levels;
                m_channels = other.m_channels;
                m_is_srgb = other.m_is_srgb;
                m_has_alpha = other.m_has_alpha;
                m_name = std::move(other.m_name);
                other.m_pixels = nullptr;
                other.m_width = 0;
                other.m_height = 0;
                other.m_mip_levels = 1;
                other.m_channels = 0;
                other.m_is_srgb = false;
                other.m_has_alpha = false;
            }
            return *this;
        }
    };

    // 材质数据（从 glTF 提取）
    struct MaterialData {
        std::string name;

        // PBR 参数
        glm::vec4 base_color_factor = glm::vec4(1.0f);
        float metallic_factor = 1.0f;
        float roughness_factor = 1.0f;
        glm::vec3 emissive_factor = glm::vec3(0.0f);
        float normal_scale = 1.0f;
        float occlusion_strength = 1.0f;
        float alpha_cutoff = 0.5f;
        bool double_sided = false;
        bool alpha_mode_opaque = true;
        // 0: OPAQUE, 1: MASK, 2: BLEND
        int alpha_mode = 0;

        // 纹理索引（指向 TextureData 列表中的索引，-1 表示无纹理）
        int base_color_texture_index = -1;
        int metallic_roughness_texture_index = -1;
        int normal_texture_index = -1;
        int occlusion_texture_index = -1;
        int emissive_texture_index = -1;

        // base color 贴图是否真的带 alpha 通道。
        // 很多资源把半透明区域的 diffuse 烘焙成黑色, 但导出成无 alpha 的 JPG,
        // 结果 BLEND 材质的 alpha 恒为 1.0 (完全遮住后面的物体)。
        // 需要用这个标志判断, 在 GPU 端退化处理。
        bool base_color_texture_has_alpha = true;
    };

    // -------------------------------------------------------------------------
    // 动画轨道
    //
    // 一条轨道 = 某个节点的某个属性 (T/R/S) 随时间的采样序列。
    // 采样点用扁平数组存储, 便于直接序列化到二进制。
    // -------------------------------------------------------------------------
    struct AnimationChannel {
        enum class Path : uint8_t {
            Translation = 0,
            Rotation    = 1,  // 四元数 (x, y, z, w)
            Scale       = 2,
            Weights     = 3,  // Morph Target 权重
        };

        // 目标节点在 SceneData::nodes 中的索引
        int32_t target_node{-1};
        Path    path{Path::Translation};

        // 0 = LINEAR, 1 = STEP, 2 = CUBICSPLINE
        // CUBICSPLINE 时 values 每个关键帧存 3 组 (in-tangent, value, out-tangent)
        uint8_t interpolation{0};

        // 关键帧时间 (秒), 长度 = keyframe_count
        std::vector<float> times;

        // 采样值。每个关键帧的维数:
        //   Translation / Scale -> 3
        //   Rotation            -> 4 (quat)
        //   Weights             -> 1 (Morph)
        uint32_t value_dimension{3};
        std::vector<float> values;  // 长度 = keyframe_count * value_dimension

        uint32_t keyframeCount() const {
            return static_cast<uint32_t>(times.size());
        }
    };

    struct AnimationClip {
        std::string name;
        // 所有轨道中最晚的结束时间
        float duration{0.0f};
        std::vector<AnimationChannel> channels;
    };

    // -------------------------------------------------------------------------
    // 骨骼
    // -------------------------------------------------------------------------
    struct SkeletonJoint {
        // 在 SceneData::nodes 中的索引
        int32_t node_index{-1};
        // 逆绑定矩阵 (Inverse Bind Matrix)
        glm::mat4 inverse_bind_matrix{1.0f};
        // 父关节在 m_joints 中的索引, -1 = 根
        int32_t parent_joint{-1};
    };

    struct SkeletonData {
        std::string name;
        std::vector<SkeletonJoint> joints;
        // 每个被蒙皮网格的顶点受 4 根骨骼影响
        // 顶点属性里存 joint_index / weight, 这里只保存骨骼层级与 IB 矩阵
    };

    // 场景数据（完整 glTF 场景）
    struct SceneData {
        std::vector<StaticMeshData> meshes;
        std::vector<MaterialData> materials;
        std::vector<std::shared_ptr<TextureData>> textures;

        // 节点层级（可选）
        struct Node {
            std::string name;
            glm::mat4 local_transform{1.0f};
            std::vector<int> children;
            int mesh_index = -1;
            int skin_index = -1;
        };
        std::vector<Node> nodes;
        std::vector<int> root_nodes;

        // ---------------------------------------------------------------------
        // 动画
        // ---------------------------------------------------------------------
        std::vector<AnimationClip> animations;

        // ---------------------------------------------------------------------
        // 骨骼 (蒙皮)
        // ---------------------------------------------------------------------
        std::vector<SkeletonData> skins;

        // 导入时归一化掉的缩放 (与网格/骨骼空间一致), 骨骼构建时用它统一单位
        float import_scale = 1.0f;
    };



    enum RHIDefaultSamplerType
    {
        Default_Sampler_Linear,
        Default_Sampler_Nearest,
        // 深度比较采样器: compareEnable=true, compareOp=LessOrEqual。
        // 配合 GLSL sampler2DShadow 使用, 硬件自动做 2x2 PCF。
        Default_Sampler_Shadow
    };


}

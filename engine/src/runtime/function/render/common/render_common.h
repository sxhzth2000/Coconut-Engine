//
// Created by tanhao on 2026/7/30.
//

#pragma once

#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>
#include <vulkan/vulkan.hpp>

namespace Coconut {

    // -------------------------------------------------------------------------
    // 环形缓冲 (global storage buffer) 布局
    //
    //  3 帧在飞, 每一帧有自己的 per-frame / per-draw 区域, 避免 CPU 写入的数据
    //  被上一帧还在读取的 GPU 覆盖。
    //
    //  [frame * 512, ...)                     : 第 frame 帧的 per-frame 数据
    //  [k_per_draw_offset + frame*region + i*k_per_draw_stride) : 第 frame 帧第 i 个 draw 实例 slot
    //
    //  dynamic offset 必须对齐 minStorageBufferOffsetAlignment, 统一使用 256B。
    // -------------------------------------------------------------------------
    constexpr uint32_t k_max_frames_in_flight = 3;

    // 级联阴影 (CSM): 4 级级联打包进一张 4096x4096 D32 图集 (2x2 tiles, 每级 2048x2048)。
    // 每级视图分别用 viewport/scissor 限制在自己的 tile 内渲染;
    // shader 中 k_shadow_atlas_tiles 必须与此处一致。
    constexpr uint32_t k_shadow_cascade_count = 4;
    constexpr uint32_t k_shadow_atlas_tiles   = 2;
    constexpr uint32_t k_shadow_atlas_size    = 4096;
    constexpr uint32_t k_shadow_tile_size     = k_shadow_atlas_size / k_shadow_atlas_tiles;

    constexpr uint32_t k_max_draw_calls = 1024;
    constexpr uint32_t k_max_bones_per_draw = 64;  // 与 mesh.vert / k_max_skeleton_joints 一致
    // per-frame 区域: 容纳 proj/view + 4 级级联矩阵 (256B) + 级联参数, 按 256B 对齐
    constexpr vk::DeviceSize k_per_frame_section_size = 1024;
    // per-draw slot = model_matrix(64) + bone_matrices(64 * 64) + reserved(3 * 64) = 4352
    // 对齐到 minStorageBufferOffsetAlignment (256); reserved 同时让 shader 侧
    // VulkanMeshInstance 数组元素 stride 与 slot stride 一致 (多实例按 gl_InstanceIndex 寻址)
    constexpr vk::DeviceSize k_per_draw_stride = 4352;

    // mesh shader 中 per-draw instance 数组长度, 必须与 mesh.vert / direct_light_shadow.vert 一致
    constexpr uint32_t k_mesh_per_drawcall_max_instance_count = 64;

    // 实例组描述符 range: dynamic offset 指向组起始 slot, 最多覆盖 64 个连续实例 slot
    constexpr vk::DeviceSize k_per_draw_group_range =
        k_per_draw_stride * k_mesh_per_drawcall_max_instance_count;

    // 每帧实例 slot 上限仍是 k_max_draw_calls; 末尾多留 (max_instance - 1) 个 slot,
    // 保证任意组起点的 dynamic offset + group_range 都不越过 buffer
    constexpr uint32_t k_per_draw_slots_per_frame =
        k_max_draw_calls + k_mesh_per_drawcall_max_instance_count - 1;
    constexpr vk::DeviceSize k_per_draw_frame_stride =
        k_per_draw_stride * k_per_draw_slots_per_frame;
    constexpr vk::DeviceSize k_per_draw_offset = k_per_frame_section_size * k_max_frames_in_flight;
    constexpr vk::DeviceSize k_global_storage_buffer_size =
        k_per_draw_offset + k_per_draw_frame_stride * k_max_frames_in_flight;

    // -------------------------------------------------------------------------
    // per-frame storage buffer (set = 0, binding = 0)
    // 必须与 mesh.vert / deferred_lighting.frag / forward_lighting.frag 中的
    // PerFrameBufferObject 完全一致
    // -------------------------------------------------------------------------
    struct MeshPerframeStorageBufferObject
    {
        glm::mat4 proj_view_matrix{1.0f};
        glm::mat4 inverse_proj_view_matrix{1.0f};
        glm::vec4 camera_position{0.0f, 0.0f, 0.0f, 1.0f};
        // xyz: 相机前向 (世界空间单位向量), w: 预留。级联按视图空间深度选择
        glm::vec4 camera_forward{0.0f, 0.0f, -1.0f, 0.0f};
        glm::vec4 light_direction{0.0f, -1.0f, 0.0f, 1.0f};   // xyz: 光线传播方向, w: 强度
        glm::vec4 light_color{1.0f, 1.0f, 1.0f, 0.1f};        // rgb: 颜色, w: 环境光强度
        glm::vec4 point_light_position{0.0f, 0.0f, 0.0f, 1.0f}; // xyz: 位置, w: 影响半径
        glm::vec4 point_light_color{1.0f, 1.0f, 1.0f, 0.0f};  // rgb: 颜色, w: 强度
        // x: near, y: far, z: swapchain 是否 sRGB
        // w: 透明材质的不透明度倍率 (0..1), 由 ImGui 实时调节
        glm::vec4 camera_near_far{0.1f, 100.0f, 0.0f, 1.0f};
        // 级联阴影: 每级级联各自的光空间裁剪矩阵, 索引 = cascade
        glm::mat4 light_space_matrices[k_shadow_cascade_count]{};
        // x: 世界空间深度 bias (m), y: 1 = 启用阴影, z: 级联数, w: 预留
        glm::vec4 shadow_params{0.015f, 1.0f, static_cast<float>(k_shadow_cascade_count), 0.0f};
        // 每级级联的视图空间远平面距离 (m), 最后一个即最大阴影距离
        glm::vec4 cascade_splits{1.0f, 2.0f, 4.0f, 8.0f};
        // 每级级联的归一化深度 bias (世界 bias / 该级深度跨度)
        glm::vec4 cascade_bias{0.001f};
        // 每级级联单个阴影像素对应的世界尺寸 (m), shader 用它做法线偏移
        glm::vec4 cascade_texel_world{0.01f};
    };

    static_assert(sizeof(MeshPerframeStorageBufferObject) == 560,
                  "MeshPerframeStorageBufferObject layout must match the GLSL std430 block");
    static_assert(sizeof(MeshPerframeStorageBufferObject) <= k_per_frame_section_size,
                  "per-frame section is too small for MeshPerframeStorageBufferObject");

    // -------------------------------------------------------------------------
    // per-draw storage buffer (set = 0, binding = 1)
    // 每个 draw call 占据一个 slot, 通过 dynamic offset 选中
    //
    // 除模型矩阵外还携带骨骼变换: 蒙皮顶点在顶点着色器里用权重混合
    // bone_matrices[joint] 得到 skin_matrix, 再乘 model_matrix 得到世界坐标。
    // 非蒙皮 draw call 的权重全为 0, 不会读取骨骼数组。
    // -------------------------------------------------------------------------
    struct MeshPerdrawcallStorageBufferObject
    {
        glm::mat4 model_matrix{1.0f};
        glm::mat4 bone_matrices[k_max_bones_per_draw]{};
        // 填充到 k_per_draw_stride: shader 侧 VulkanMeshInstance 末尾同样有 3 个保留 mat4,
        // 使 std430 数组元素 stride == slot stride (多实例 gl_InstanceIndex 寻址)
        glm::mat4 reserved[3]{};
    };

    static_assert(sizeof(MeshPerdrawcallStorageBufferObject) == k_per_draw_stride,
                  "MeshPerdrawcallStorageBufferObject layout must match the GLSL std430 block");

    // -------------------------------------------------------------------------
    // PBR 材质 uniform buffer (set = 1, binding = 0)
    // 必须与 mesh_gbuffer.frag 中的 MaterialUniformObject 完全一致
    // -------------------------------------------------------------------------
    struct PBRMaterialUniformObject
    {
        glm::vec4 base_color_factor{1.0f}; //16 byte
        glm::vec4 emissive_factor{0.0f};  // w 未使用
        float     metallic_factor = 1.0f;
        float     roughness_factor = 1.0f;
        float     normal_scale = 1.0f;
        float     occlusion_strength = 1.0f;
        uint32_t  alpha_mode = 0;        // 0: OPAQUE, 1: MASK, 2: BLEND // 4 byte
        uint32_t  is_double_sided = 0;
        float     alpha_cutoff = 0.5f;
        // 1: base color 贴图带 alpha 通道, 可以信任采样出的 alpha
        // 0: 贴图无 alpha (如 JPEG), 采样 alpha 恒为 1, 透明材质需要退化处理
        float     has_alpha_texture = 0.0f;
        // 世界空间平铺: x = 每米重复次数 (0 = 关闭, 用网格自带 UV),
        // yzw 预留。地面等平面材质开启后, 放大/旋转/平移时贴图自动平铺,
        // 纹素密度恒定, 不会随物体缩放被拉伸。
        glm::vec4 world_uv_tiling{0.0f};
    };

    static_assert(sizeof(PBRMaterialUniformObject) == 80,
                  "PBRMaterialUniformObject layout must match the GLSL std140 block");

}  // namespace Coconut

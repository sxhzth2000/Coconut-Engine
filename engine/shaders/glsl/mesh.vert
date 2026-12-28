#version 450

// -----------------------------------------------------------------------------
// G-Buffer pass vertex shader
//
// set = 0, binding = 0 : per frame data (proj/view matrix, camera ...)
// set = 0, binding = 1 : per instance group data (model matrix + bone matrices, dynamic offset)
//                       gl_InstanceIndex = 组内实例序号 (single instance 时为 0)
// -----------------------------------------------------------------------------

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec3 in_tangent;
layout(location = 3) in vec2 in_texcoord;
layout(location = 4) in vec4 in_joints;    // 4 个关节下标 (0..63)
layout(location = 5) in vec4 in_weights;   // 4 个蒙皮权重 (全 0 = 非蒙皮顶点)

layout(location = 0) out vec3 out_world_position;
layout(location = 1) out vec3 out_normal;
layout(location = 2) out vec3 out_tangent;
layout(location = 3) out vec2 out_texcoord;

struct PerFrameBufferObject
{
    mat4 proj_view_matrix;
    mat4 inverse_proj_view_matrix;
    vec4 camera_position;
    vec4 camera_forward;        // xyz: 相机前向 (世界空间), w: 预留
    vec4 light_direction;       // xyz: 光线传播方向, w: 强度
    vec4 light_color;           // rgb: 颜色, w: 环境光强度
    vec4 point_light_position;  // xyz: 位置, w: 半径
    vec4 point_light_color;     // rgb: 颜色, w: 强度
    vec4 camera_near_far;       // x: near, y: far, z: swapchain 是否 sRGB, w: 透明材质不透明度倍率
    mat4 light_space_matrices[4]; // 级联阴影: 每级的光空间矩阵
    vec4 shadow_params;         // x: 世界 bias (m), y: 启用, z: 级联数, w: 预留
    vec4 cascade_splits;        // 每级级联的视图空间远平面距离 (m)
    vec4 cascade_bias;          // 每级级联的归一化深度 bias
    vec4 cascade_texel_world;   // 每级级联单像素世界尺寸 (m)
};

layout(set = 0, binding = 0, std430) readonly buffer PerFrameBuffer
{
    PerFrameBufferObject frame;
};

#define m_mesh_per_drawcall_max_instance_count 64
#define m_max_bones_per_draw 64

struct VulkanMeshInstance
{
    mat4 model_matrix;
    mat4 bone_matrices[m_max_bones_per_draw];
    // 填充到 4352B, 与 C++ k_per_draw_stride / MeshPerdrawcallStorageBufferObject 一致:
    // 一次 instanced draw 内用 gl_InstanceIndex 索引组内第 N 个实例
    mat4 reserved[3];
};

layout(set = 0, binding = 1, std430) readonly buffer PerDrawcallBuffer
{
    VulkanMeshInstance mesh_instances[m_mesh_per_drawcall_max_instance_count];
};

void main()
{
    // 只按字段访问 SSBO, 不整体拷贝 VulkanMeshInstance:
    // 整体拷贝会让每个顶点读取 model_matrix + 64 个骨骼矩阵 (约 1040B/顶点)。
    const mat4 model_matrix = mesh_instances[gl_InstanceIndex].model_matrix;

    // ---- 蒙皮: skin_matrix = sum_i weight_i * bone_matrices[joint_i] ----
    // 非蒙皮顶点 weights 全 0, skin_matrix 保持单位矩阵, 不读骨骼数据。
    mat4 skin_matrix = mat4(1.0);
    const float weight_sum = in_weights.x + in_weights.y + in_weights.z + in_weights.w;
    if (weight_sum > 0.0001)
    {
        const int j0 = clamp(int(in_joints.x + 0.5), 0, m_max_bones_per_draw - 1);
        const int j1 = clamp(int(in_joints.y + 0.5), 0, m_max_bones_per_draw - 1);
        const int j2 = clamp(int(in_joints.z + 0.5), 0, m_max_bones_per_draw - 1);
        const int j3 = clamp(int(in_joints.w + 0.5), 0, m_max_bones_per_draw - 1);
        skin_matrix = in_weights.x * mesh_instances[gl_InstanceIndex].bone_matrices[j0] +
                      in_weights.y * mesh_instances[gl_InstanceIndex].bone_matrices[j1] +
                      in_weights.z * mesh_instances[gl_InstanceIndex].bone_matrices[j2] +
                      in_weights.w * mesh_instances[gl_InstanceIndex].bone_matrices[j3];
    }

    const vec4 local_position = skin_matrix * vec4(in_position, 1.0);
    const vec4 world_position = model_matrix * local_position;

    out_world_position = world_position.xyz;

    const mat3 model_linear = mat3(model_matrix);
    const mat3 skin_linear  = mat3(skin_matrix);

    out_normal   = normalize(model_linear * (skin_linear * in_normal));
    out_tangent  = normalize(model_linear * (skin_linear * in_tangent));
    out_texcoord = in_texcoord;

    gl_Position = frame.proj_view_matrix * world_position;
}

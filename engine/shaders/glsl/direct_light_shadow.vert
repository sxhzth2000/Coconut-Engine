#version 450

layout(location = 0) in vec3 in_position;
layout(location = 4) in vec4 in_joints;
layout(location = 5) in vec4 in_weights;

layout(push_constant) uniform PushConstants {
    mat4 light_space_matrix;
} pc;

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

    // 与 mesh.vert 相同的蒙皮逻辑, 保证蒙皮物体投影与主通道形状一致
    mat4 skin_matrix = mat4(1.0);
    const float weight_sum = in_weights.x + in_weights.y + in_weights.z + in_weights.w;
    if (weight_sum > 0.0001)
    {
        const int j0 = clamp(int(in_joints.x + 0.5), 0, m_max_bones_per_draw - 1);
        const int j1 = clamp(int(in_joints.y + 0.5), 0, m_max_bones_per_draw - 1);
        const int j2 = clamp(int(in_joints.z + 0.5), 0, m_max_bones_per_draw - 1);
        const int j3 = clamp(int(in_joints.w + 0.5), 0, m_max_bones_per_draw - 1);
        // 每根骨骼只读取用到的那个 mat4 (动态索引直接落到 SSBO)
        skin_matrix = in_weights.x * mesh_instances[gl_InstanceIndex].bone_matrices[j0] +
                      in_weights.y * mesh_instances[gl_InstanceIndex].bone_matrices[j1] +
                      in_weights.z * mesh_instances[gl_InstanceIndex].bone_matrices[j2] +
                      in_weights.w * mesh_instances[gl_InstanceIndex].bone_matrices[j3];
    }

    gl_Position = pc.light_space_matrix * model_matrix * skin_matrix * vec4(in_position, 1.0);
}

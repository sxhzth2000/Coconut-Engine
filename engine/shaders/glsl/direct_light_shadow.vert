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
};

layout(set = 0, binding = 1, std430) readonly buffer PerDrawcallBuffer
{
    VulkanMeshInstance mesh_instances[m_mesh_per_drawcall_max_instance_count];
};

void main()
{
    const VulkanMeshInstance instance = mesh_instances[gl_InstanceIndex];
    const mat4 model_matrix = instance.model_matrix;

    // 与 mesh.vert 相同的蒙皮逻辑, 保证蒙皮物体投影与主通道形状一致
    mat4 skin_matrix = mat4(1.0);
    const float weight_sum = in_weights.x + in_weights.y + in_weights.z + in_weights.w;
    if (weight_sum > 0.0001)
    {
        const int j0 = clamp(int(in_joints.x + 0.5), 0, m_max_bones_per_draw - 1);
        const int j1 = clamp(int(in_joints.y + 0.5), 0, m_max_bones_per_draw - 1);
        const int j2 = clamp(int(in_joints.z + 0.5), 0, m_max_bones_per_draw - 1);
        const int j3 = clamp(int(in_joints.w + 0.5), 0, m_max_bones_per_draw - 1);
        skin_matrix = in_weights.x * instance.bone_matrices[j0] +
                      in_weights.y * instance.bone_matrices[j1] +
                      in_weights.z * instance.bone_matrices[j2] +
                      in_weights.w * instance.bone_matrices[j3];
    }

    gl_Position = pc.light_space_matrix * model_matrix * skin_matrix * vec4(in_position, 1.0);
}

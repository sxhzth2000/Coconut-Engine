#version 450

layout(location = 0) in vec3 in_position;

layout(push_constant) uniform PushConstants {
    mat4 light_space_matrix;
} pc;

#define m_mesh_per_drawcall_max_instance_count 64

struct VulkanMeshInstance
{
    mat4 model_matrix;
};

layout(set = 0, binding = 1, std430) readonly buffer PerDrawcallBuffer
{
    VulkanMeshInstance mesh_instances[m_mesh_per_drawcall_max_instance_count];
};

void main()
{
    const mat4 model_matrix = mesh_instances[gl_InstanceIndex].model_matrix;
    gl_Position = pc.light_space_matrix * model_matrix * vec4(in_position, 1.0);
}

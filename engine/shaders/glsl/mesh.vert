#version 450

// -----------------------------------------------------------------------------
// G-Buffer pass vertex shader
//
// set = 0, binding = 0 : per frame data (proj/view matrix, camera ...)
// set = 0, binding = 1 : per draw call data (model matrix array, dynamic offset)
// -----------------------------------------------------------------------------

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec3 in_tangent;
layout(location = 3) in vec2 in_texcoord;

layout(location = 0) out vec3 out_world_position;
layout(location = 1) out vec3 out_normal;
layout(location = 2) out vec3 out_tangent;
layout(location = 3) out vec2 out_texcoord;

struct PerFrameBufferObject
{
    mat4 proj_view_matrix;
    mat4 inverse_proj_view_matrix;
    vec4 camera_position;
    vec4 light_direction;       // xyz: 光线传播方向, w: 强度
    vec4 light_color;           // rgb: 颜色, w: 环境光强度
    vec4 point_light_position;  // xyz: 位置, w: 半径
    vec4 point_light_color;     // rgb: 颜色, w: 强度
    vec4 camera_near_far;       // x: near, y: far, z: swapchain 是否 sRGB, w: 透明材质不透明度倍率
    mat4 light_space_matrix;
    vec4 shadow_params;         // x: bias, y: enable, z/w: reserved
};

layout(set = 0, binding = 0, std430) readonly buffer PerFrameBuffer
{
    PerFrameBufferObject frame;
};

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

    const vec4 world_position = model_matrix * vec4(in_position, 1.0);

    out_world_position = world_position.xyz;

    // 这里的节点变换只包含旋转/平移/等比缩放, 可以直接使用 mat3
    const mat3 normal_matrix = mat3(model_matrix);

    out_normal  = normalize(normal_matrix * in_normal);
    out_tangent = normalize(normal_matrix * in_tangent);
    out_texcoord = in_texcoord;

    gl_Position = frame.proj_view_matrix * world_position;
}

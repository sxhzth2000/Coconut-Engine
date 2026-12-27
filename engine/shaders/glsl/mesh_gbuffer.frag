#version 450

// -----------------------------------------------------------------------------
// G-Buffer pass fragment shader
//
// 输出布局:
//   location 0 (RGBA8 Unorm) : rgb = world normal (encoded), a = ambient occlusion
//   location 1 (RGBA8 Unorm) : r = metallic, g = roughness, b = specular, a = emissive 亮度
//   location 2 (RGBA8 Srgb)  : rgb = albedo (linear -> sRGB 由附件自动编码)
// -----------------------------------------------------------------------------

layout(location = 0) in vec3 in_world_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec3 in_tangent;
layout(location = 3) in vec2 in_texcoord;

layout(location = 0) out vec4 out_gbuffer_a;
layout(location = 1) out vec4 out_gbuffer_b;
layout(location = 2) out vec4 out_gbuffer_c;

struct MaterialUniformObject
{
    vec4  base_color_factor;
    vec4  emissive_factor;
    float metallic_factor;
    float roughness_factor;
    float normal_scale;
    float occlusion_strength;
    uint  alpha_mode;        // 0: OPAQUE, 1: MASK, 2: BLEND
    uint  is_double_sided;
    float alpha_cutoff;
    float has_alpha_texture; // 1: 贴图带 alpha, 0: 贴图无 alpha (JPEG)
    // x: 世界空间平铺密度 (每米重复次数, 0 = 关闭, 用顶点 UV)
    vec4  world_uv_tiling;
};

layout(set = 1, binding = 0) uniform MaterialBuffer
{
    MaterialUniformObject material;
};

layout(set = 1, binding = 1) uniform sampler2D base_color_texture_sampler;
layout(set = 1, binding = 2) uniform sampler2D metallic_roughness_texture_sampler;
layout(set = 1, binding = 3) uniform sampler2D normal_texture_sampler;
layout(set = 1, binding = 4) uniform sampler2D occlusion_texture_sampler;
layout(set = 1, binding = 5) uniform sampler2D emissive_color_texture_sampler;

vec3 encodeNormal(vec3 normal)
{
    return normal * 0.5 + 0.5;
}

void main()
{
    // 0. 切线空间基 (先算出来, 世界空间 UV 投影也要用)
    vec3 normal  = normalize(in_normal);
    vec3 tangent = in_tangent - normal * dot(normal, in_tangent);
    const bool has_tangent = length(tangent) > 1e-4;
    vec3 bitangent = vec3(0.0);

    if (has_tangent)
    {
        tangent   = normalize(tangent);
        bitangent = normalize(cross(normal, tangent));
    }

    // 贴图坐标: 普通材质用网格自带 UV; 地面类材质 (world_uv_tiling.x > 0) 把
    // 世界坐标投影到切线平面, 每米重复次数固定 -> 物体放大/缩小/旋转后贴图
    // 自动平铺, 纹素密度不变 (不会拉伸变糊)。
    vec2 uv = in_texcoord;
    if (material.world_uv_tiling.x > 0.0 && has_tangent)
    {
        uv = vec2(dot(in_world_position, tangent), dot(in_world_position, bitangent)) *
             material.world_uv_tiling.x;
    }

    // 1. base color (贴图是 sRGB, 采样后已经是线性空间)
    vec4 base_color = texture(base_color_texture_sampler, uv) * material.base_color_factor;

    // 延迟渲染的 G-Buffer 只能保存不透明表面:
    //   MASK  材质按 alpha_cutoff 做裁剪
    //   BLEND 材质由 CPU 端过滤, 交由 forward lighting subpass 处理;
    //         这里再 discard 一次作为双保险 (避免 CPU/GPU 判断不一致时写入 G-Buffer)
    if (material.alpha_mode == 2u)
    {
        discard;
    }

    if (material.alpha_mode == 1u && base_color.a < material.alpha_cutoff)
    {
        discard;
    }

    // 2. world normal (法线贴图 + TBN)
    if (has_tangent)
    {
        vec3 tangent_space_normal = texture(normal_texture_sampler, uv).xyz * 2.0 - 1.0;
        tangent_space_normal.xy *= material.normal_scale;

        normal = normalize(mat3(tangent, bitangent, normal) * tangent_space_normal);
    }

    // 3. metallic / roughness (glTF: G = roughness, B = metallic)
    const vec2 metallic_roughness = texture(metallic_roughness_texture_sampler, uv).yz;

    const float metallic  = clamp(metallic_roughness.y * material.metallic_factor, 0.0, 1.0);
    const float roughness = clamp(metallic_roughness.x * material.roughness_factor, 0.04, 1.0);

    // 4. ambient occlusion
    const float occlusion =
        texture(occlusion_texture_sampler, uv).r * material.occlusion_strength;

    // 5. emissive (offline 只保存亮度, 颜色用 albedo 近似, deferred lighting 中展开)
    const vec3 emissive_color =
        texture(emissive_color_texture_sampler, uv).rgb * material.emissive_factor.rgb;
    const float emissive_intensity =
        dot(emissive_color, vec3(0.2126, 0.7152, 0.0722));

    // 6. write g-buffer
    out_gbuffer_a = vec4(encodeNormal(normalize(normal)), occlusion);
    out_gbuffer_b = vec4(metallic, roughness, 1.0, emissive_intensity);
    out_gbuffer_c = vec4(base_color.rgb, 1.0);
}

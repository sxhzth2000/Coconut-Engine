#version 450

// -----------------------------------------------------------------------------
// Forward lighting pass fragment shader (透明材质)
//
// 延迟渲染的 G-Buffer 无法保存半透明表面, 因此 alphaMode == BLEND 的材质
// 在 G-Buffer 阶段被丢弃, 改由这个前向 pass 在延迟光照结果之上做混合。
//
// 输入: 与 mesh.vert 输出一致 (世界坐标 / 法线 / 切线 / UV)
// 输出: 预乘 alpha 的线性颜色, 由硬件在 sRGB 附件上做 alpha 混合
// -----------------------------------------------------------------------------

layout(location = 0) in vec3 in_world_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec3 in_tangent;
layout(location = 3) in vec2 in_texcoord;

layout(location = 0) out vec4 out_color;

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
    mat4 light_space_matrices[4]; // 级联阴影: 每级的光空间矩阵 (forward 暂不使用)
    vec4 shadow_params;         // x: 世界 bias (m), y: 启用, z: 级联数, w: 预留
    vec4 cascade_splits;        // 每级级联的视图空间远平面距离 (m)
    vec4 cascade_bias;          // 每级级联的归一化深度 bias
    vec4 cascade_texel_world;   // 每级级联单像素世界尺寸 (m)
};

layout(set = 0, binding = 0, std430) readonly buffer PerFrameBuffer
{
    PerFrameBufferObject frame;
};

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

const float PI = 3.14159265359;

float distributionGGX(vec3 N, vec3 H, float roughness)
{
    const float a      = roughness * roughness;
    const float a2     = a * a;
    const float NdotH  = max(dot(N, H), 0.0);
    const float NdotH2 = NdotH * NdotH;

    const float denominator = NdotH2 * (a2 - 1.0) + 1.0;

    return a2 / max(PI * denominator * denominator, 0.0001);
}

float geometrySchlickGGX(float NdotV, float roughness)
{
    const float r = roughness + 1.0;
    const float k = (r * r) / 8.0;

    return NdotV / (NdotV * (1.0 - k) + k);
}

float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness)
{
    const float NdotV = max(dot(N, V), 0.0);
    const float NdotL = max(dot(N, L), 0.0);

    return geometrySchlickGGX(NdotV, roughness) * geometrySchlickGGX(NdotL, roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0)
{
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 evaluateBRDF(vec3 N, vec3 V, vec3 L, vec3 albedo, float metallic, float roughness, vec3 radiance)
{
    const vec3 H = normalize(V + L);

    const float NDF = distributionGGX(N, H, roughness);
    const float G   = geometrySmith(N, V, L, roughness);

    const vec3 F0 = mix(vec3(0.04), albedo, metallic);
    const vec3 F  = fresnelSchlick(max(dot(H, V), 0.0), F0);

    const vec3 numerator    = NDF * G * F;
    const float denominator = 4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0) + 0.0001;
    const vec3 specular     = numerator / denominator;

    const vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);

    const float NdotL = max(dot(N, L), 0.0);

    return (kD * albedo / PI + specular) * radiance * NdotL;
}

vec3 acesToneMap(vec3 color)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;

    return clamp((color * (a * color + b)) / (color * (c * color + d) + e), 0.0, 1.0);
}

void main()
{
    // 0. 切线空间基 + 贴图坐标
    vec3 normal = normalize(in_normal);

    if (material.is_double_sided != 0u && !gl_FrontFacing)
    {
        normal = -normal;
    }

    vec3 tangent = in_tangent - normal * dot(normal, in_tangent);
    const bool has_tangent = length(tangent) > 1e-4;
    vec3 bitangent = vec3(0.0);

    if (has_tangent)
    {
        tangent   = normalize(tangent);
        bitangent = normalize(cross(normal, tangent));
    }

    // 普通材质用网格自带 UV; world_uv_tiling.x > 0 的材质 (地面等) 按世界
    // 位置在切线平面上平铺, 缩放/旋转后纹素密度不变, 贴图自动重复不拉伸。
    vec2 uv = in_texcoord;
    if (material.world_uv_tiling.x > 0.0 && has_tangent)
    {
        uv = vec2(dot(in_world_position, tangent), dot(in_world_position, bitangent)) *
             material.world_uv_tiling.x;
    }

    // 1. base color
    const vec4 base_color_sample = texture(base_color_texture_sampler, uv);
    const vec4 base_color        = base_color_sample * material.base_color_factor;

    // -------------------------------------------------------------------------
    // alpha 来源
    //
    // base_color.a 同时包含两处 alpha 来源:
    //   - baseColorFactor.a : 没有贴图的玻璃件, 透明度就写在这里 (glTF 很常见,
    //                         例如 vec4(0,0,0,0.25) 的车窗)
    //   - baseColorTexture.a: 带 alpha 通道的 PNG/TGA (镂空网格、贴图蒙版)
    // 之前只看贴图 alpha、再用亮度去"猜"透明度, 结果 factor.a = 0.25 的车窗
    // 被算成约 0.02, 等于完全看不见。
    // -------------------------------------------------------------------------
    const bool has_real_alpha =
        (material.has_alpha_texture > 0.5) || (material.base_color_factor.a < 0.999);

    // -------------------------------------------------------------------------
    // UI 可调的兜底不透明度 (frame.camera_near_far.w)
    //
    // 只对"没有真实 alpha"的 BLEND 材质生效 (alpha 恒为 1, 例如 JPEG 烘焙)。
    // 这里把滑杆当作"目标等效不透明度" (0 = 全透明, 1 = 完全不透明):
    // 双面材质分两遍绘制, 两层混合后的等效不透明度是 1-(1-a)^2,
    // 反解单遍 alpha:  a = 1 - sqrt(1 - target)
    // -------------------------------------------------------------------------
    const float target_opacity = clamp(frame.camera_near_far.w, 0.0, 1.0);
    const float per_pass_alpha = 1.0 - sqrt(max(1.0 - target_opacity, 0.0));

    // 有真实 alpha: 直接用材质值 (两层叠加由硬件混合给出)
    // 没有: 用滑杆兜底, 保证还能调出"玻璃感"
    float alpha = has_real_alpha ? base_color.a : per_pass_alpha;

    // 2. world normal (法线贴图 + TBN)
    if (has_tangent)
    {
        vec3 tangent_space_normal = texture(normal_texture_sampler, uv).xyz * 2.0 - 1.0;
        tangent_space_normal.xy *= material.normal_scale;

        normal = normalize(mat3(tangent, bitangent, normal) * tangent_space_normal);
    }

    // 3. metallic / roughness (glTF: G = roughness, B = metallic)
    //    注意: glTF 的 metallicFactor / roughnessFactor 缺省值是 1.0,
    //    真实数值基本都来自贴图通道, 所以判定材质类型必须用这里的乘积结果,
    //    不能用 CPU 端传入的因子。
    const vec2 metallic_roughness = texture(metallic_roughness_texture_sampler, uv).yz;

    const float metallic  = clamp(metallic_roughness.y * material.metallic_factor, 0.0, 1.0);
    const float roughness = clamp(metallic_roughness.x * material.roughness_factor, 0.04, 1.0);

    const float occlusion =
        texture(occlusion_texture_sampler, uv).r * material.occlusion_strength;

    // 4. 前向光照 (与 deferred lighting 使用相同的 BRDF)
    const vec3 N = normal;
    const vec3 V = normalize(frame.camera_position.xyz - in_world_position);

    vec3 albedo = base_color.rgb;

    vec3 color = vec3(0.0);

    // 4.1 主方向光
    const vec3 L_directional = normalize(-frame.light_direction.xyz);
    const vec3 directional_radiance = frame.light_color.rgb * frame.light_direction.w;

    color += evaluateBRDF(N, V, L_directional, albedo, metallic, roughness, directional_radiance);

    // 4.2 点光源
    const vec3  to_point_light = frame.point_light_position.xyz - in_world_position;
    const float point_distance = length(to_point_light);
    const float point_range    = max(frame.point_light_position.w, 1e-4);

    if (point_distance < point_range)
    {
        const vec3  L_point = to_point_light / max(point_distance, 1e-5);
        const float attenuation =
            pow(clamp(1.0 - point_distance / point_range, 0.0, 1.0), 2.0);

        const vec3 point_radiance = frame.point_light_color.rgb * frame.point_light_color.w;

        color += evaluateBRDF(N, V, L_point, albedo, metallic, roughness,
                              point_radiance * attenuation);
    }

    // 4.3 自发光
    const vec3 emissive_color =
        texture(emissive_color_texture_sampler, uv).rgb * material.emissive_factor.rgb;
    color += emissive_color;

    // 4.4 环境光 (与 deferred lighting 一致)
    color += albedo * frame.light_color.w * occlusion;

    // 5. 玻璃/双面透明材质: 掠射角处反射更强、更不透明 (Fresnel)
    //
    //    只把 alpha 往"更不透明"方向推, 基数是当前材质 alpha,
    //    所以 factor alpha = 0.25 的玻璃在边缘最多到 0.4, 不会凭空变成实体。
    const float NdotV   = clamp(dot(N, V), 0.0, 1.0);
    const float fresnel = pow(1.0 - NdotV, 5.0);

    const float rim_alpha = alpha * 1.6;
    alpha = mix(alpha, clamp(rim_alpha, 0.0, 1.0), fresnel);

    // 6. 完全透明时直接跳过, 省掉一次混合
    if (alpha <= 0.002)
    {
        discard;
    }

    // 7. tone mapping + (可选) gamma 编码, 与 deferred lighting 保持一致
    color = acesToneMap(color);

    if (frame.camera_near_far.z < 0.5)
    {
        color = pow(color, vec3(1.0 / 2.2));
    }

    out_color = vec4(color, alpha);
}

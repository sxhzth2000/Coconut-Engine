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
    vec4 light_direction;       // xyz: 光线传播方向, w: 强度
    vec4 light_color;           // rgb: 颜色, w: 环境光强度
    vec4 point_light_position;  // xyz: 位置, w: 半径
    vec4 point_light_color;     // rgb: 颜色, w: 强度
    vec4 camera_near_far;       // x: near, y: far, z: swapchain 是否 sRGB, w: 透明材质不透明度倍率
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
    // 1. base color
    const vec4 base_color_sample = texture(base_color_texture_sampler, in_texcoord);
    const vec4 base_color        = base_color_sample * material.base_color_factor;

    // -------------------------------------------------------------------------
    // alpha 来源判定
    //
    // base color 贴图无 alpha 通道时 (例如导出成 JPEG), 采样到的 alpha 恒为 1.0,
    // alphaMode = BLEND 完全失效。这类资源还有一个典型特征: 半透明区域的
    // diffuse 被烘焙成黑色, 于是画出来就是一块纯黑的不透明面片, 把后面的物体
    // 彻底遮住。
    //
    // 这种情况没有可靠的 alpha 数据可用, 只能按"伪玻璃"处理:
    //   1) 用一个固定的基础不透明度, 保证能透出后面的物体
    //   2) 用亮度调制: 黑色区域本来就是全透明的, 亮的地方保留更高的不透明度
    //   3) diffuse 近黑时补一个中性玻璃基色, 否则反射/环境光乘上黑色仍然是黑
    // -------------------------------------------------------------------------
    const bool alpha_from_texture = material.has_alpha_texture > 0.5;

    // 无 alpha 的 BLEND 材质才需要兜底
    const bool needs_alpha_fallback = !alpha_from_texture;

    // -------------------------------------------------------------------------
    // UI 可调的透明材质不透明度 (frame.camera_near_far.w)
    //
    // 这里直接把它当作"目标等效不透明度" (0 = 全透明, 1 = 完全不透明),
    // 而不是单遍 alpha 的倍率。原因:
    //   - 双面透明材质分两遍绘制 (先背面、再正面), 两层混合后的等效不透明度是
    //     target = 1-(1-a)^2, 直接改 a 时观感变化被平方压得几乎看不出来;
    //   - 让滑杆直接对应最终观感, 用户拖到 0 就是完全透明, 拖到 1 就是不透明,
    //     整个区间都是有效调节范围。
    //
    // 由 target 反解单遍 alpha:  a = 1 - sqrt(1 - target)
    // -------------------------------------------------------------------------
    const float target_opacity  = clamp(frame.camera_near_far.w, 0.0, 1.0);
    const float per_pass_alpha  = 1.0 - sqrt(max(1.0 - target_opacity, 0.0));

    float alpha = per_pass_alpha;

    if (alpha_from_texture)
    {
        // 有 alpha 贴图: 用纹理 alpha 做形状调制
        alpha = per_pass_alpha * base_color.a;
    }
    else
    {
        // 无 alpha 贴图 (diffuse 被烘焙成黑色): 用亮度区分
        // "本来就是透明"的黑色区域和真正的实体部分, 黑色区域更透明
        const float source_luminance = dot(base_color.rgb, vec3(0.2126, 0.7152, 0.0722));
        const float color_gate       = smoothstep(0.0, 0.25, source_luminance);

        alpha = per_pass_alpha * mix(0.35, 1.0, color_gate);
    }

    // 2. world normal (法线贴图 + TBN, 背面按双面材质翻转)
    vec3 normal = normalize(in_normal);

    if (material.is_double_sided != 0u && !gl_FrontFacing)
    {
        normal = -normal;
    }

    vec3 tangent = in_tangent - normal * dot(normal, in_tangent);

    if (length(tangent) > 1e-4)
    {
        tangent = normalize(tangent);

        const vec3 bitangent = normalize(cross(normal, tangent));

        vec3 tangent_space_normal = texture(normal_texture_sampler, in_texcoord).xyz * 2.0 - 1.0;
        tangent_space_normal.xy *= material.normal_scale;

        normal = normalize(mat3(tangent, bitangent, normal) * tangent_space_normal);
    }

    // 3. metallic / roughness (glTF: G = roughness, B = metallic)
    //    注意: glTF 的 metallicFactor / roughnessFactor 缺省值是 1.0,
    //    真实数值基本都来自贴图通道, 所以判定材质类型必须用这里的乘积结果,
    //    不能用 CPU 端传入的因子。
    const vec2 metallic_roughness = texture(metallic_roughness_texture_sampler, in_texcoord).yz;

    const float metallic  = clamp(metallic_roughness.y * material.metallic_factor, 0.0, 1.0);
    const float roughness = clamp(metallic_roughness.x * material.roughness_factor, 0.04, 1.0);

    const float occlusion =
        texture(occlusion_texture_sampler, in_texcoord).r * material.occlusion_strength;

    // 4. 前向光照 (与 deferred lighting 使用相同的 BRDF)
    const vec3 N = normal;
    const vec3 V = normalize(frame.camera_position.xyz - in_world_position);

    vec3 albedo = base_color.rgb;

    // 无 alpha 的透明材质: diffuse 被烘焙成黑色, 直接用会让它变成一块黑片。
    //
    // 但补偿不能给太亮: 真实玻璃几乎没有漫反射, 可见部分基本来自反射和高光。
    // 如果补到接近中灰 (0.7 左右), 半透明叠加后会像蒙了一层白雾, 画面发糊。
    // 这里给一个很弱的冷色基色, 只保证高光和边缘反射有东西可以乘。
    if (needs_alpha_fallback)
    {
        const float albedo_luminance = dot(albedo, vec3(0.2126, 0.7152, 0.0722));
        const float black_gate       = 1.0 - clamp(albedo_luminance / 0.25, 0.0, 1.0);

        // 玻璃基色偏冷、偏暗, 只在近黑处按比例混入
        albedo = mix(albedo, vec3(0.22, 0.26, 0.30), black_gate * 0.75);
    }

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
        texture(emissive_color_texture_sampler, in_texcoord).rgb * material.emissive_factor.rgb;
    color += emissive_color;

    // 4.4 环境光 (与 deferred lighting 一致)
    //
    // 玻璃的漫反射应当压得很低: 真实玻璃可见部分主要是反射和透射, 几乎没有
    // 漫反射。这里如果按普通 PBR 全额加环境光, 而且这还是两遍绘制 (背面+正面)
    // 各加一次, 叠在钟面上就会形成一层灰白的"雾", 也就是画面发糊的观感。
    const float ambient_weight = needs_alpha_fallback ? 0.30 : 1.0;
    color += albedo * frame.light_color.w * occlusion * ambient_weight;

    // 5. 玻璃/双面透明材质: 掠射角处反射更强、更不透明 (Fresnel)
    //
    //    边缘增强的范围也跟着 UI 的目标值走, 否则把滑杆拖到 0 时边缘仍然很实,
    //    看起来像物体没有真正变透明。
    //    写法: 只把 alpha 往"每遍上限"方向推, 上限由 target_opacity 决定。
    const float NdotV   = clamp(dot(N, V), 0.0, 1.0);
    const float fresnel = pow(1.0 - NdotV, 5.0);

    // 掠射角最多把单遍 alpha 提升到 per_pass_alpha 的 1.6 倍,
    // 且不超过完全不透明; target_opacity = 0 时不会产生任何提升。
    const float rim_alpha = per_pass_alpha * 1.6;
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

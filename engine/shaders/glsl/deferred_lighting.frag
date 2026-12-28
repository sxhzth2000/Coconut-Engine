#version 450

// -----------------------------------------------------------------------------
// Deferred lighting (fullscreen pass)
//
// 读取 G-Buffer input attachment, 用 Cook-Torrance PBR 计算方向光 + 点光 + 环境光,
// 结果写入 swapchain image.
// -----------------------------------------------------------------------------

layout(input_attachment_index = 0, set = 0, binding = 0) uniform subpassInput in_gbuffer_a;
layout(input_attachment_index = 1, set = 0, binding = 1) uniform subpassInput in_gbuffer_b;
layout(input_attachment_index = 2, set = 0, binding = 2) uniform subpassInput in_gbuffer_c;
layout(input_attachment_index = 3, set = 0, binding = 3) uniform subpassInput in_scene_depth;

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

layout(set = 0, binding = 4, std430) readonly buffer PerFrameBuffer
{
    PerFrameBufferObject frame;
};

// 环境贴图 (equirectangular HDR, 由 EXR 解码上传)
// 未加载时绑定默认 1x1 黑色贴图, 环境光贡献为 0 (退化到 frame.light_color.w)
layout(set = 0, binding = 5) uniform sampler2D in_environment_map;

// 方向光阴影贴图 (depth)
layout(set = 0, binding = 6) uniform sampler2D in_shadow_map;

layout(location = 0) in vec2 in_texcoord;
layout(location = 0) out vec4 out_color;

const float PI = 3.14159265359;

// -----------------------------------------------------------------------------
// Cook-Torrance BRDF
// -----------------------------------------------------------------------------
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

// 方向向量 -> equirectangular UV
//   u = atan(z, x) / (2π) + 0.5
//   v = acos(y) / π
vec2 directionToEquirectUV(vec3 dir)
{
    dir = normalize(dir);
    const float u = atan(dir.z, dir.x) * (0.5 / PI) + 0.5;
    const float v = acos(clamp(dir.y, -1.0, 1.0)) / PI;
    return vec2(u, v);
}

vec3 sampleEnvironment(vec3 dir)
{
    // 必须显式指定 LOD: equirect 的 u 在 atan(z, x) 的 ±π 处有跳变 (接缝/世界 -X 方向)。
    // 用隐式导数的 texture() 采样时, 跨接缝的像素 dudx ≈ 1 -> LOD 被算到最高级 mip (1x1 平均色),
    // 在画面上表现为一条贯穿上下的亮白色竖线。天空背景本来就该用全分辨率 LOD0。
    return textureLod(in_environment_map, directionToEquirectUV(dir), 0.0).rgb;
}

// 带 LOD 的环境采样: 环境图上传时已生成完整 mip 链 (见 createHdrTextureFromFloatPixels)
//   lod = 0          : 原始全分辨率 HDR 环境 (天空背景)
//   lod 随粗糙度增大  : 预滤波后的模糊环境, 太阳等极亮像素已被摊平
vec3 sampleEnvironmentLod(vec3 dir, float lod)
{
    return textureLod(in_environment_map, directionToEquirectUV(dir), lod).rgb;
}

float environmentMaxLod()
{
    return max(float(textureQueryLevels(in_environment_map) - 1), 0.0);
}

float calculateDirectShadow(vec3 world_position, vec3 N, vec3 L)
{
    if (frame.shadow_params.y < 0.5) {
        return 0.0;
    }

    // 沿法线做少量偏移，减少自遮挡(acne)同时避免过度 peter-panning。
    // 正交阴影图 40m/4096 ≈ 9.8mm 一个纹素，1 个纹素左右的偏移足够压住 acne。
    float n_dot_l = max(dot(N, L), 0.0);
    vec3 normal_offset = N * (1.0 - n_dot_l) * 0.01;
    vec4 light_space_pos = frame.light_space_matrix * vec4(world_position + normal_offset, 1.0);
    vec3 proj_coords = light_space_pos.xyz / light_space_pos.w;

    // NDC xy [-1,1] -> UV [0,1]; Vulkan 深度已是 [0,1]
    proj_coords.xy = proj_coords.xy * 0.5 + 0.5;

    // 边界检查: 包含 z < 0 (片元在光源近平面之前)
    if (proj_coords.z < 0.0 || proj_coords.z > 1.0 ||
        proj_coords.x < 0.0 || proj_coords.x > 1.0 ||
        proj_coords.y < 0.0 || proj_coords.y > 1.0) {
        return 0.0;
    }

    float current_depth = proj_coords.z;

    // clamp dot(N,L), 避免背光面 bias 异常放大
    float bias = max(frame.shadow_params.x * (1.0 - n_dot_l), frame.shadow_params.x * 0.15);

    vec2 texel_size = 1.0 / vec2(textureSize(in_shadow_map, 0));

    // 透视投影下, 远处纹素覆盖的世界面积更大, 按 w 缩放偏移;
    // 正交投影下 w = 1, 缩放因子退化为常数, 不影响结果
    // 5x5 核相邻采样间隔 1 个纹素 (之前 0.12 让整个核只有 ±0.24 纹素, 等于没做 PCF)
    float pcf_scale = max(light_space_pos.w, 1.0) * 1.0;

    // 用屏幕坐标抖动旋转采样核, 打散固定采样的规律性图案
    float jitter = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);
    float angle = jitter * 6.2831853;
    float c = cos(angle);
    float s = sin(angle);
    mat2 rot = mat2(c, -s, s, c);

    // 5x5 PCF + 轻微加权，边缘更柔和
    const float kernel[5] = float[](0.135, 0.225, 0.28, 0.225, 0.135);
    float shadow = 0.0;
    float weight_sum = 0.0;
    for (int x = -2; x <= 2; ++x) {
        for (int y = -2; y <= 2; ++y) {
            float w = kernel[x + 2] * kernel[y + 2];
            vec2 offset = rot * vec2(float(x), float(y)) * texel_size * pcf_scale;
            float pcf_depth = texture(in_shadow_map, proj_coords.xy + offset).r;
            shadow += ((current_depth - bias > pcf_depth) ? 1.0 : 0.0) * w;
            weight_sum += w;
        }
    }
    shadow /= max(weight_sum, 0.0001);

    // 距离阴影边界渐隐，避免硬切
    vec2 fade_uv = smoothstep(vec2(0.0), vec2(0.05), proj_coords.xy) *
                   (1.0 - smoothstep(vec2(0.95), vec2(1.0), proj_coords.xy));
    float edge_fade = fade_uv.x * fade_uv.y;
    return shadow * edge_fade;
}

// 环境 BRDF 近似 (Karis 2013, UE4 的 split-sum 简化版)
// 返回 F0 的缩放与偏置, 用于粗糙度相关的镜面反射
vec2 envBRDFApprox(float roughness, float NdotV)
{
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    const vec4 r  = roughness * c0 + c1;
    const float a004 = min(r.x * r.x, exp2(-9.28 * NdotV)) * r.x + r.y;
    return vec2(-1.04, 1.04) * a004 + r.zw;
}

void main()
{
    // 1. 读取 G-Buffer
    const float depth = subpassLoad(in_scene_depth).r;

    const vec4 gbuffer_a = subpassLoad(in_gbuffer_a);
    const vec4 gbuffer_b = subpassLoad(in_gbuffer_b);
    const vec4 gbuffer_c = subpassLoad(in_gbuffer_c);

    vec3 color = vec3(0.0);

    // 背景 (没有几何体): 直接显示环境贴图, 便于验证 IBL 贴图绑定是否成功
    if (depth >= 1.0)
    {
        // 由屏幕坐标反推视线方向, 采样环境贴图作为天空
        const vec2 ndc = in_texcoord * 2.0 - 1.0;
        const vec4 far_h = frame.inverse_proj_view_matrix * vec4(ndc, 1.0, 1.0);
        const vec3 far_pos = far_h.xyz / far_h.w;
        const vec3 view_dir = normalize(far_pos - frame.camera_position.xyz);

        vec3 sky = sampleEnvironment(view_dir);
        // 天空本身也做 tone mapping, 否则 HDR 太阳会直接爆白
        sky = acesToneMap(sky * frame.light_color.w);
        color = sky;
    }
    else
    {
        // 2. 由深度重建世界坐标
        const vec2 ndc = in_texcoord * 2.0 - 1.0;

        const vec4 world_position_h = frame.inverse_proj_view_matrix * vec4(ndc, depth, 1.0);
        const vec3 world_position   = world_position_h.xyz / world_position_h.w;

        // 3. 解码 G-Buffer
        const vec3  world_normal = normalize(gbuffer_a.xyz * 2.0 - 1.0);
        const float occlusion    = gbuffer_a.a;

        const float metallic  = gbuffer_b.r;
        const float roughness = clamp(gbuffer_b.g, 0.04, 1.0);

        const vec3 albedo = gbuffer_c.rgb;

        const vec3 N = world_normal;
        const vec3 V = normalize(frame.camera_position.xyz - world_position);

        // 4. 主方向光
        const vec3 L_directional = normalize(-frame.light_direction.xyz);
        const vec3 directional_radiance =
            frame.light_color.rgb * frame.light_direction.w;

        const float shadow = calculateDirectShadow(world_position, N, L_directional);
        color += (1.0 - shadow) * evaluateBRDF(N, V, L_directional, albedo, metallic, roughness,
                                               directional_radiance);

        // 5. 点光源
        const vec3  to_point_light = frame.point_light_position.xyz - world_position;
        const float point_distance = length(to_point_light);
        const float point_range    = max(frame.point_light_position.w, 1e-4);

        if (point_distance < point_range)
        {
            const vec3  L_point = to_point_light / max(point_distance, 1e-5);
            const float attenuation =
                pow(clamp(1.0 - point_distance / point_range, 0.0, 1.0), 2.0);

            const vec3 point_radiance =
                frame.point_light_color.rgb * frame.point_light_color.w;

            color += evaluateBRDF(N, V, L_point, albedo, metallic, roughness,
                                  point_radiance * attenuation);
        }

        // 6. 自发光 (G-Buffer b.a 保存亮度)
        color += albedo * gbuffer_b.a;

        // 7. 基于图像的环境光照 (IBL)
        //
        //    frame.light_color.w 作为环境光强度 (UI 可调)。
        //    环境贴图未加载时 (绑定 1x1 黑图) IBL 贡献为 0,
        //    退化到原来的常数环境项, 保证不黑屏。
        {
            const float env_intensity = frame.light_color.w;
            const float max_lod = environmentMaxLod();

            // -- 7a. 间接漫反射: 采样 mip 链高层近似半球 irradiance --
            //     不能直接采样 LOD0: 原始 HDR 环境图里的太阳像素会被当成一个极窄的强光,
            //     物体旋转时法线扫过亮斑 -> 整面亮度瞬间暴涨 (颜色闪烁)。
            //     取最高级下面两级 (4x2 / 2x1), 既把亮斑摊平, 又保留天空/地面的大致方向分布。
            const float diffuse_lod = max(max_lod - 2.0, 0.0);
            const vec3 irradiance = sampleEnvironmentLod(N, diffuse_lod);
            const vec3 diffuse_ibl = albedo * irradiance * env_intensity;

            // -- 7b. 间接镜面反射: 按粗糙度选预滤波 mip, 不再固定采样 LOD0 --
            const vec3 R = reflect(-V, N);

            // 粗糙度越大, 采样方向越向法线收拢, 采样 LOD 越高 (越模糊)
            const vec3 spec_dir = normalize(mix(R, N, roughness * roughness));
            const vec3 spec_color = sampleEnvironmentLod(spec_dir, roughness * max_lod);

            const vec3 F0 = mix(vec3(0.04), albedo, metallic);
            const vec2 env_brdf = envBRDFApprox(roughness, max(dot(N, V), 0.0));
            const vec3 specular_ibl =
                spec_color * (F0 * env_brdf.x + env_brdf.y) * env_intensity;

            // 金属材质没有漫反射
            color += (diffuse_ibl * (1.0 - metallic) + specular_ibl) * occlusion;

            // 环境贴图未加载时 (采样全黑) 用常数环境项兜底, 避免完全无光
            if (env_intensity > 0.0)
            {
                color += albedo * env_intensity * occlusion * 0.02;
            }
        }
    }

    // 8. tone mapping + (可选) gamma 编码
    color = acesToneMap(color);

    if (frame.camera_near_far.z < 0.5)
    {
        color = pow(color, vec3(1.0 / 2.2));
    }

    out_color = vec4(color, 1.0);
}

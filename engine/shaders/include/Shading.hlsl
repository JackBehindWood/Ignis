// The one surface shading function, so the forward and deferred paths cannot drift apart.
#include "Bindings.hlsl"
#include "BRDF.hlsl"
#include "Tonemap.hlsl"
#include "Lights.hlsl"
#include "Shadows.hlsl"
#include "Ltc.hlsl"
#include "Media.hlsl"

struct SurfaceData
{
    float3 world_pos;
    float3 normal;
    float3 albedo;
    float3 emissive;
    float  roughness;
    float  metallic;
    float  occlusion;
    uint2  pixel;
};

// The views of one material channel. Takes the values as the material gave them, before any clamping.
bool material_debug_view(SurfaceData s, out float3 colour)
{
    colour = float3(0.0, 0.0, 0.0);
    switch (g_frame.debug_mode)
    {
        case DEBUG_MODE_ALBEDO:    colour = linear_to_srgb(s.albedo); return true;
        case DEBUG_MODE_NORMALS:   colour = s.normal * 0.5 + 0.5; return true;
        case DEBUG_MODE_ROUGHNESS: colour = s.roughness.xxx; return true;
        case DEBUG_MODE_METALLIC:  colour = s.metallic.xxx; return true;
        case DEBUG_MODE_OCCLUSION: colour = s.occlusion.xxx; return true;
        case DEBUG_MODE_EMISSIVE:  colour = linear_to_srgb(saturate(s.emissive / k_legacy_scale)); return true;
        default:                   return false;
    }
}

struct Lighting
{
    float3 diffuse;
    float3 specular;
};

void shade_light(inout Lighting sum, SurfaceData s, float3 radiance, float3 V, float3 L, float3 F0)
{
    float3 H     = normalize(V + L);
    float  NdotV = max(dot(s.normal, V), 1e-4);
    float  NdotL = saturate(dot(s.normal, L));
    float  NdotH = saturate(dot(s.normal, H));
    float  VdotH = saturate(dot(V, H));
    float  a2    = s.roughness * s.roughness * s.roughness * s.roughness;

    float3 F   = F_Schlick(VdotH, F0);
    float  D   = D_GGX(NdotH, a2);
    float  Vis = V_SmithGGXCorrelated(NdotV, NdotL, a2);
    float3 kD  = (1.0 - F) * (1.0 - s.metallic);

    sum.diffuse += kD * s.albedo / PI * NdotL * radiance;
    sum.specular += D * Vis * F * NdotL * radiance;
}

// How much of the sun the march on screen lets through; all of it where none was made for this surface.
float contact_shadow(SurfaceData s)
{
    uint2 size;
    g_contact.GetDimensions(size.x, size.y);
    if (size.x <= 1)
    {
        return 1.0;
    }
    // Made at half size: the four texels around the pixel that are of this surface, by nearness. At a silhouette none
    // may be, and then nothing is shown.
    float depth = dot(g_frame.cluster_depth_plane.xyz, s.world_pos) + g_frame.cluster_depth_plane.w;
    float2 at     = float2(s.pixel) * 0.5 - 0.25;
    int2   first  = int2(floor(at));
    float2 along  = at - float2(first);
    float  sum    = 0.0;
    float  weight = 0.0;
    for (uint i = 0; i < 4; ++i)
    {
        int2   corner = int2(i & 1, i >> 1);
        float2 found  = g_contact.Load(int3(clamp(first + corner, int2(0, 0), int2(size) - 1), 0));
        float2 near_  = lerp(1.0 - along, along, float2(corner));
        float  w      = abs(found.y - depth) < 0.02 * depth ? near_.x * near_.y + 1e-3 : 0.0;
        sum += found.x * w;
        weight += w;
    }
    return weight > 0.0 ? sum / weight : 1.0;
}

float sun_shadow(SurfaceData s, int shadow_index, float3 L)
{
    float lit = directional_shadow(shadow_index, s.world_pos, s.normal, L, s.pixel);
    return lit > 0.0 ? min(lit, contact_shadow(s)) : lit;
}

void shade_directional(inout Lighting sum, SurfaceData s, float3 V, float3 F0)
{
    for (uint i = 0; i < g_frame.num_directional_lights; ++i)
    {
        LightData light    = g_lights[i];
        float3    L        = normalize(-light.direction);
        float3    radiance = light.color * light.intensity;
        if (dot(s.normal, L) > 0.0)
        {
            radiance *= sun_shadow(s, light.shadow_index, L);
        }

        shade_light(sum, s, radiance, V, L, F0);
    }
}

void shade_rect(inout Lighting sum, SurfaceData s, LightData light, float3 V, float3 F0)
{
    float3 to_light = light.position - s.world_pos;
    float  window   = range_window(length(to_light), light.radius);
    if (window <= 0.0 || dot(to_light, rect_normal(light)) >= 0.0)
    {
        return;
    }
    float3 U        = light.direction;
    float3 W        = rect_half_v(light);
    float3 radiance = light.color * light.intensity * window / (4.0 * length(U) * length(W));

    // Wound so that the vector form factor points up for a surface the light faces.
    float3 p0 = to_light - U - W;
    float3 p1 = to_light - U + W;
    float3 p2 = to_light + U + W;
    float3 p3 = to_light + U - W;

    float    NdotV = saturate(dot(s.normal, V));
    float3x3 basis = ltc_basis(s.normal, V);
    float2   uv    = ltc_uv(float2(s.roughness, sqrt(1.0 - NdotV)));
    float4   m     = g_ltc_matrix.SampleLevel(g_ibl_sampler, uv, 0.0);
    float4   a     = g_ltc_amplitude.SampleLevel(g_ibl_sampler, uv, 0.0);
    float3x3 minv  = float3x3(m.x, 0.0, m.z, 0.0, 1.0, 0.0, m.y, 0.0, m.w);
    float3   F     = F0 * a.x + (1.0 - F0) * a.y;
    // Diffuse loses what a point light at the centre would, so the two agree.
    float3   H     = normalize(V + normalize(to_light));
    float3   kD    = (1.0 - F_Schlick(saturate(dot(V, H)), F0)) * (1.0 - s.metallic);

    sum.diffuse += kD * s.albedo * radiance * ltc_form_factor(p0, p1, p2, p3, basis);
    sum.specular += F * radiance * ltc_form_factor(p0, p1, p2, p3, mul(minv, basis));
}

// The point and spot lights to shade a position with: its cluster's list, or all of them without clusters.
struct LightList
{
    uint base;
    uint count;
};

LightList punctual_lights(float3 world_pos)
{
    LightList list;
    list.base  = 0u;
    list.count = g_frame.num_punctual_lights;
    if (g_frame.cluster_params.z == 0.0)
    {
        return list;
    }
    float4 clip  = mul(g_frame.cluster_view_projection, float4(world_pos, 1.0));
    float2 uv    = saturate(clip.xy / clip.w * 0.5 + 0.5);
    uint2  tile  = min(uint2(uv * float2(CLUSTER_COLUMNS, CLUSTER_ROWS)),
                       uint2(CLUSTER_COLUMNS - 1u, CLUSTER_ROWS - 1u));
    float  depth = dot(g_frame.cluster_depth_plane.xyz, world_pos) + g_frame.cluster_depth_plane.w;
    uint   slice = cluster_slice(depth, g_frame.cluster_params);

    list.base  = ((slice * CLUSTER_ROWS + tile.y) * CLUSTER_COLUMNS + tile.x) * CLUSTER_STRIDE;
    list.count = min(g_light_clusters[list.base], CLUSTER_STRIDE - 1u);
    return list;
}

LightData punctual_light(LightList list, uint i)
{
    uint index = g_frame.num_directional_lights + i;
    if (g_frame.cluster_params.z != 0.0)
    {
        index = g_light_clusters[list.base + 1u + i];
    }
    return g_lights[index];
}

// A rectangle is seen from its centre, and the filter widens with its size.
float punctual_shadow(LightData light, SurfaceData s)
{
    float3 L = normalize(light.position - s.world_pos);
    if (light.type == LIGHT_SPOT)
    {
        return local_shadow(light.shadow_index, light.position, s.world_pos, s.normal, L, s.pixel);
    }
    return point_shadow(light.shadow_index, light.position, s.world_pos, s.normal, L, s.pixel);
}

void shade_punctual(inout Lighting sum, SurfaceData s, float3 V, float3 F0)
{
    LightList list = punctual_lights(s.world_pos);
    for (uint i = 0; i < list.count; ++i)
    {
        LightData light = punctual_light(list, i);
        if (light.type == LIGHT_RECT)
        {
            Lighting area = (Lighting)0;
            shade_rect(area, s, light, V, F0);
            if (any(area.diffuse + area.specular > 0.0))
            {
                float seen = punctual_shadow(light, s);
                sum.diffuse += area.diffuse * seen;
                sum.specular += area.specular * seen;
            }
            continue;
        }
        float3    to_light = light.position - s.world_pos;
        float     dist     = length(to_light);
        float3    L        = to_light / max(dist, 1e-4);
        float3 radiance = light.color * light.intensity * distance_attenuation(dist, light.radius)
                          * cone_attenuation(light.direction, L, light.angle_scale, light.angle_offset);
        // The maps are only read where the light arrives.
        if (dot(s.normal, L) <= 0.0 || all(radiance <= 0.0))
        {
            continue;
        }
        radiance *= punctual_shadow(light, s);

        shade_light(sum, s, radiance, V, L, F0);
    }
}

// How many local lights reach the surface, by range and cone: dark, blue, green, yellow, then red.
float3 light_count_colour(SurfaceData s)
{
    uint count = 0;
    LightList list = punctual_lights(s.world_pos);
    for (uint i = 0; i < list.count; ++i)
    {
        LightData light    = punctual_light(list, i);
        float3    to_light = light.position - s.world_pos;
        float     dist     = length(to_light);
        float3    L        = to_light / max(dist, 1e-4);
        bool      reaches  = distance_attenuation(dist, light.radius)
                           * cone_attenuation(light.direction, L, light.angle_scale, light.angle_offset) > 0.0;
        if (light.type == LIGHT_RECT)
        {
            reaches = range_window(dist, light.radius) > 0.0 && dot(to_light, rect_normal(light)) < 0.0;
        }
        if (reaches)
        {
            ++count;
        }
    }

    static const float3 k_heat[5] = { float3(0.05, 0.05, 0.15), float3(0.0, 0.35, 1.0), float3(0.2, 0.9, 0.2),
                                      float3(1.0, 0.9, 0.0), float3(1.0, 0.1, 0.0) };
    float facing = saturate(dot(s.normal, normalize(g_frame.camera_world_pos - s.world_pos)));
    return k_heat[min(count, 4u)] * (0.6 + 0.4 * facing);
}

// How long the surface's cluster list is: dark, blue, green, yellow, red, and magenta where it overflowed. Every
// other cluster is darker, so their edges show.
float3 light_cluster_colour(SurfaceData s)
{
    LightList list    = punctual_lights(s.world_pos);
    uint      cluster = list.base / CLUSTER_STRIDE;
    uint      cell    = cluster % CLUSTER_COLUMNS + cluster / CLUSTER_COLUMNS % CLUSTER_ROWS
                + cluster / (CLUSTER_COLUMNS * CLUSTER_ROWS);
    float     shade   = (cell & 1u) != 0u ? 0.75 : 1.0;
    static const float3 k_heat[6] = { float3(0.05, 0.05, 0.15), float3(0.0, 0.35, 1.0), float3(0.2, 0.9, 0.2),
                                      float3(1.0, 0.9, 0.0), float3(1.0, 0.1, 0.0), float3(1.0, 0.0, 1.0) };
    uint band = uint(list.count > 0u) + uint(list.count > 4u) + uint(list.count > 16u) + uint(list.count > 64u);
    if (g_frame.cluster_params.z != 0.0 && g_light_clusters[list.base] > list.count)
    {
        band = 5u; // overflowed
    }
    return k_heat[band] * shade;
}

// Where a world direction is in the environment maps, which turn with the sky.
float3 sky_direction(float3 d)
{
    float c = g_frame.sky_rotation.x;
    float n = g_frame.sky_rotation.y;
    return float3(d.x * c - d.z * n, d.y, d.x * n + d.z * c);
}

// What screen space effects found about the surface.
struct ScreenLight
{
    bool   found;
    float  visibility; // how much of the sky around it is in the open
    float3 bent;       // the mean open direction
    float3 bounce;     // light other surfaces send it
    float4 reflected;  // what a traced reflection found, by how sure it is, and how sure
};

ScreenLight screen_light(SurfaceData s)
{
    ScreenLight light;
    light.found      = false;
    light.visibility = 1.0;
    light.bent       = s.normal;
    light.bounce     = float3(0.0, 0.0, 0.0);

    light.reflected  = float4(0.0, 0.0, 0.0, 0.0);

    // 1x1 and zero where a view has no screen data.
    uint2 size;
    g_screen_depth.GetDimensions(size.x, size.y);
    int2 pixel = int2(min(s.pixel, size - 1));
    if (g_frame.sample_count > 1 && size.x > 1)
    {
        // The data is of each pixel's closest sample. At a silhouette take a neighbour of this surface, or nothing.
        float  depth      = dot(g_frame.cluster_depth_plane.xyz, s.world_pos) + g_frame.cluster_depth_plane.w;
        int2   offsets[5] = { int2(0, 0), int2(1, 0), int2(-1, 0), int2(0, 1), int2(0, -1) };
        bool   matched    = false;
        for (uint i = 0; i < 5 && !matched; ++i)
        {
            int2 q = clamp(pixel + offsets[i], int2(0, 0), int2(size) - 1);
            if (abs(g_screen_depth.Load(int3(q, 0)) - depth) < 0.02 * depth)
            {
                pixel   = q;
                matched = true;
            }
        }
        if (!matched)
        {
            return light;
        }
    }

    uint2 specular_size;
    g_screen_specular.GetDimensions(specular_size.x, specular_size.y);
    light.reflected = g_screen_specular.Load(int3(min(uint2(pixel), specular_size - 1), 0));

    uint2 bent_size;
    g_screen_bent.GetDimensions(bent_size.x, bent_size.y);
    int2   texel = int2(min(uint2(pixel), bent_size - 1));
    float4 bent  = g_screen_bent.Load(int3(texel, 0));
    if (bent.a == 0.0)
    {
        return light;
    }
    float4 indirect  = g_screen_indirect.Load(int3(texel, 0));
    light.found      = true;
    light.visibility = indirect.a;
    light.bent       = normalize(bent.xyz * 2.0 - 1.0);
    light.bounce     = indirect.rgb;
    return light;
}

// How much of one cone, of half angle `a`, another of half angle `b` covers when their axes are `d` apart.
float cone_overlap(float a, float b, float d)
{
    float inner = abs(a - b);
    float share = a >= b ? 1.0 : (1.0 - cos(a)) / max(1.0 - cos(b), 1e-4);
    return share * smoothstep(0.0, 1.0, 1.0 - saturate((d - inner) / max(a + b - inner, 1e-4)));
}

// The part of the reflection lobe that sees past the occluders, relative to a surface with none (Jimenez et al. 2016).
float specular_visibility(ScreenLight screen, float3 N, float3 R, float roughness)
{
    float open = acos(sqrt(saturate(1.0 - screen.visibility)));
    float lobe = max(acos(exp2(-3.32193 * roughness * roughness)), 0.02);
    float seen = cone_overlap(open, lobe, acos(clamp(dot(screen.bent, R), -1.0, 1.0)));
    float most = cone_overlap(0.5 * PI, lobe, acos(clamp(dot(N, R), -1.0, 1.0)));
    return saturate(seen / max(most, 1e-4));
}

// Occlusion as bright surfaces show it, which fill their own creases (Jimenez et al. 2016).
float3 multi_bounce(float visibility, float3 albedo)
{
    float3 a = 2.0404 * albedo - 0.3324;
    float3 b = -4.7951 * albedo + 0.6417;
    float3 c = 2.7552 * albedo + 0.6903;
    return max(visibility.xxx, ((visibility * a + b) * visibility + c) * visibility);
}

// The share of the sun that arrives, times that of every shadowed light in reach. Shown linear.
float shadow_visibility(SurfaceData s)
{
    float lit = 1.0;
    for (uint i = 0; i < g_frame.num_directional_lights; ++i)
    {
        LightData light = g_lights[i];
        if (light.shadow_index >= 0)
        {
            lit = sun_shadow(s, light.shadow_index, normalize(-light.direction));
        }
    }
    LightList list = punctual_lights(s.world_pos);
    for (uint i = 0; i < list.count; ++i)
    {
        LightData light = punctual_light(list, i);
        lit *= punctual_shadow(light, s);
    }
    return lit;
}

// The lit colour of a surface: linear HDR, or a display colour for the lighting debug views and encoded targets.
float3 shade_surface(SurfaceData s)
{
    if (g_frame.debug_mode == DEBUG_MODE_LIGHT_COUNT)
    {
        return light_count_colour(s);
    }
    if (g_frame.debug_mode == DEBUG_MODE_LIGHT_CLUSTERS)
    {
        return light_cluster_colour(s);
    }
    if (g_frame.debug_mode == DEBUG_MODE_SHADOW)
    {
        return shadow_visibility(s).xxx;
    }
    if (g_frame.debug_mode == DEBUG_MODE_AERIAL)
    {
        return linear_to_srgb(aces_filmic(media_to(s.world_pos).inscatter * exp2(g_frame.exposure)));
    }
    bool lighting_only = g_frame.debug_mode == DEBUG_MODE_LIGHTING_ONLY;
    if (lighting_only)
    {
        s.albedo   = float3(0.5, 0.5, 0.5);
        s.metallic = 0.0;
        s.emissive = float3(0.0, 0.0, 0.0);
    }

    float3 V     = normalize(g_frame.camera_world_pos - s.world_pos);
    float3 F0    = lerp(float3(0.04, 0.04, 0.04), s.albedo, s.metallic);
    float  NdotV = saturate(dot(s.normal, V));

    float2   brdf_s = g_brdf_lut.Sample(g_ibl_sampler, float2(NdotV, s.roughness)).rg;
    float3   energy = energy_compensation(F0, brdf_s);
    Lighting direct = (Lighting)0;
    shade_directional(direct, s, V, F0);
    shade_punctual(direct, s, V, F0);

    // IBL split-sum
    static const float k_max_prefilter_mip = 4.0;
    float3 F_ibl       = F_SchlickRoughness(NdotV, F0, s.roughness);
    float3 kD_ibl      = (1.0 - F_ibl) * (1.0 - s.metallic);
    ScreenLight screen = screen_light(s);
    float3 irradiance  = g_irradiance_cube.Sample(g_ibl_sampler, sky_direction(screen.bent)).rgb * g_frame.sky_scale;
    irradiance         = fog_over_sky_light(irradiance, s.world_pos, screen.bent);
    float3 diffuse_ibl = kD_ibl * s.albedo * irradiance;
    float3 R           = reflect(-V, s.normal);
    float3 prefiltered = g_prefilter_cube.SampleLevel(g_ibl_sampler, sky_direction(R),
                                                      s.roughness * k_max_prefilter_mip).rgb
                         * g_frame.sky_scale;
    prefiltered        = fog_over_sky_light(prefiltered, s.world_pos, R);
    float3 specular    = prefiltered * (F_ibl * brdf_s.x + brdf_s.y) * energy;
    direct.specular *= energy;
    // Screen and material occlusion describe the same thing at two scales, so the stronger one counts.
    float3 diffuse_occlusion  = s.occlusion.xxx;
    float  specular_occlusion = s.occlusion;
    if (screen.found)
    {
        // Bright creases fill themselves, which the bounced light already does when it is on.
        float3 around      = g_frame.screen_gi != 0.0 ? screen.visibility.xxx
                                                      : multi_bounce(screen.visibility, s.albedo);
        diffuse_occlusion  = min(diffuse_occlusion, around);
        specular_occlusion = min(specular_occlusion,
                                 specular_visibility(screen, s.normal, reflect(-V, s.normal), s.roughness));
        float direct_occlusion = lerp(1.0, screen.visibility, g_frame.screen_direct_occlusion);
        direct.diffuse *= direct_occlusion;
        direct.specular *= direct_occlusion;
    }
    diffuse_ibl *= diffuse_occlusion;
    // Zero without the effect, and already this frame's pre-exposure.
    diffuse_ibl += kD_ibl * s.albedo * screen.bounce * s.occlusion;
    specular *= specular_occlusion;
    // A traced hit replaces the sky's share rather than adding to it; no occlusion applies to what was seen.
    specular = specular * (1.0 - screen.reflected.a)
               + screen.reflected.rgb * (F_ibl * brdf_s.x + brdf_s.y) * energy;
    float3 ambient = diffuse_ibl + specular;

    if (g_frame.debug_mode >= DEBUG_MODE_DIRECT_DIFFUSE && !lighting_only)
    {
        if (g_frame.debug_mode == DEBUG_MODE_CASCADES)
        {
            static const float3 k_tints[5] = { float3(1, 0.3, 0.3), float3(0.3, 1, 0.3), float3(0.3, 0.3, 1),
                                               float3(1, 1, 0.3), float3(1, 1, 1) };
            float3 tint = k_tints[min(shadow_cascade(s.world_pos), 4u)];
            return tint * linear_to_srgb(saturate(direct.diffuse / (g_frame.pre_exposure * k_legacy_scale) + s.albedo * 0.1));
        }
        float3 term = direct.diffuse;
        if (g_frame.debug_mode == DEBUG_MODE_DIRECT_SPECULAR)   term = direct.specular;
        if (g_frame.debug_mode == DEBUG_MODE_INDIRECT_DIFFUSE)  term = diffuse_ibl;
        if (g_frame.debug_mode == DEBUG_MODE_INDIRECT_SPECULAR) term = specular;
        return linear_to_srgb(aces_filmic(term * exp2(g_frame.exposure)));
    }

    float3 colour = ambient + direct.diffuse + direct.specular + s.emissive * g_frame.pre_exposure;
    if (g_frame.debug_mode == DEBUG_MODE_NONE)
    {
        colour = apply_media(colour, s.world_pos);
    }
    if (g_frame.encode_output != 0 || lighting_only)
    {
        colour = linear_to_srgb(aces_filmic(colour * exp2(g_frame.exposure)));
    }
    return colour;
}

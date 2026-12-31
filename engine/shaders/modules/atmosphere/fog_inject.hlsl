// What each froxel takes from the light passing it and sends on towards the camera.
#include "Bindings.hlsl"
#include "Lights.hlsl"
#include "Shadows.hlsl"
#include "modules/atmosphere/Air.hlsl"
#define IG_WORLD_LIGHT_AIR_ONLY
#include "slots/WorldLight.hlsl"

struct FogView
{
    float4   forward;
    float4   right;
    float4   up;
    float4x4 previous_view_projection;
    float4   jitter;  // where in its froxel each sample lies
    float4   history; // x: how much of it, none without one; y: its light to this frame's exposure
};

ConstantBuffer<FogView> g_fog_view : register(b0, space10);
RWTexture3D<float4>     g_media    : register(u20, space9); // light gained a metre, extinction
Texture3D<float4>       g_previous : register(t21, space9); // the same, last frame

float sun_reaches(float3 world_pos)
{
    uint cascade = shadow_cascade(world_pos);
    return cascade < g_frame.num_cascades ? shadow_tap(g_shadow_cascades, cascade, world_pos) : 1.0;
}

float lamp_reaches(LightData light, float3 world_pos)
{
    if (light.shadow_index < 0)
    {
        return 1.0;
    }
    int   index = light.shadow_index;
    if (light.type != LIGHT_SPOT)
    {
        index += cube_face(world_pos - light.position);
    }
    return lerp(1.0, shadow_tap(g_shadow_local, index, world_pos), g_shadow_views[index].params.z);
}

// What a local light sends through a point, toward the camera along `dir`. `nearest` keeps a light inside the
// froxel from flaring.
float3 lamp_light(LightData light, float3 world_pos, float3 dir, float nearest)
{
    float3 to_light = light.position - world_pos;
    float  dist     = length(to_light);
    float3 L        = to_light / max(dist, 1e-4);
    float  power    = light.intensity * light.volumetric;
    float  square   = max(dist * dist, nearest * nearest);
    if (light.type == LIGHT_RECT)
    {
        // Seen as a point at its centre, sending most straight out of its face.
        float area = 4.0 * length(light.direction) * length(rect_half_v(light));
        power *= saturate(dot(rect_normal(light), -L));
        square = max(square, area / 3.14159265);
    }
    else
    {
        power *= cone_attenuation(light.direction, L, light.angle_scale, light.angle_offset);
    }
    power *= range_window(dist, light.radius) / square;
    if (power <= 0.0)
    {
        return float3(0.0, 0.0, 0.0);
    }
    return light.color * power * lamp_reaches(light, world_pos) * fog_phase(g_air.fog, dot(dir, L));
}

float3 froxel_ray(float2 grid, float2 size)
{
    float2 uv  = grid / size / g_air.fog.volume.yz;
    float2 ndc = uv * float2(2.0, -2.0) + float2(-1.0, 1.0);
    return g_fog_view.forward.xyz + g_fog_view.right.xyz * ndc.x + g_fog_view.up.xyz * ndc.y;
}

// Last frame's froxels where this one's middle was then; false where the view did not reach.
bool previous_media(float3 world_pos, out float4 media)
{
    media       = float4(0.0, 0.0, 0.0, 0.0);
    float4 clip = mul(g_fog_view.previous_view_projection, float4(world_pos, 1.0));
    if (g_fog_view.history.x <= 0.0 || clip.w <= 0.0)
    {
        return false;
    }
    float2 uv = clip.xy / clip.w * float2(0.5, -0.5) + 0.5;
    if (any(uv < 0.0) || any(uv > 1.0) || clip.w > g_air.fog.volume.x)
    {
        return false;
    }
    float3 at = float3(uv * g_air.fog.volume.yz, fog_slice_fraction(g_air.fog, clip.w));
    media     = g_previous.SampleLevel(g_ibl_sampler, at, 0.0);
    media.rgb *= g_fog_view.history.y;
    return true;
}

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    uint width, height, slices;
    g_media.GetDimensions(width, height, slices);
    if (id.x >= width || id.y >= height)
    {
        return;
    }

    float2 size   = float2(width, height);
    float3 ray    = froxel_ray(float2(id.xy) + g_fog_view.jitter.xy, size);
    float3 middle = froxel_ray(float2(id.xy) + 0.5, size);
    float3 dir    = normalize(ray);
    float3 around = fog_around(g_irradiance_cube, g_ibl_sampler) * g_air.fog.ambient_anisotropy.rgb;

    for (uint k = 0; k < slices; ++k)
    {
        float  depth     = fog_slice_depth(g_air.fog, (float(k) + g_fog_view.jitter.z) / float(slices));
        float3 world_pos = g_frame.camera_world_pos + ray * depth;
        float  extinction = fog_density_up(g_air.fog, g_air.fog.albedo_density.w,
                                           world_pos.y - g_frame.camera_world_pos.y);
        float3 light = world_light_in_air(world_pos, around);
        for (uint i = 0; i < g_frame.num_directional_lights; ++i)
        {
            LightData sun = g_lights[i];
            float power   = sun.intensity * sun.volumetric;
            if (power > 0.0)
            {
                float lit = sun.shadow_index >= 0 ? sun_reaches(world_pos) : 1.0;
                light += sun.color * power * lit * fog_phase(g_air.fog, dot(dir, normalize(-sun.direction)));
            }
        }
        float     thickness = fog_slice_depth(g_air.fog, float(k + 1) / float(slices))
                          - fog_slice_depth(g_air.fog, float(k) / float(slices));
        LightList list      = punctual_lights(world_pos);
        for (uint i = 0; i < list.count; ++i)
        {
            light += lamp_light(punctual_light(list, i), world_pos, dir, 0.5 * thickness);
        }
        float4 media = float4(light * g_air.fog.albedo_density.rgb * extinction, extinction);
        float4 last;
        float  centre = fog_slice_depth(g_air.fog, (float(k) + 0.5) / float(slices));
        if (previous_media(g_frame.camera_world_pos + middle * centre, last))
        {
            media = lerp(media, last, g_fog_view.history.x);
        }
        g_media[uint3(id.xy, k)] = media;
    }
}

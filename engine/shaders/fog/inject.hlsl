// What each froxel takes from the light passing it and sends on towards the camera.
#include "Bindings.hlsl"
#include "Lights.hlsl"
#include "Shadows.hlsl"

struct FogView
{
    float4 forward;
    float4 right;
    float4 up;
};

ConstantBuffer<FogView> g_fog_view : register(b0, space10);
RWTexture3D<float4>     g_media    : register(u20, space9); // light gained a metre, extinction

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
    return light.color * power * lamp_reaches(light, world_pos) * fog_phase(g_frame.fog, dot(dir, L));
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

    float2 uv    = (float2(id.xy) + 0.5) / float2(width, height) / g_frame.fog.volume.yz;
    float2 ndc   = uv * float2(2.0, -2.0) + float2(-1.0, 1.0);
    float3 ray   = g_fog_view.forward.xyz + g_fog_view.right.xyz * ndc.x + g_fog_view.up.xyz * ndc.y;
    float3 dir   = normalize(ray);
    float3 around = fog_around(g_irradiance_cube, g_ibl_sampler) * g_frame.fog.ambient_anisotropy.rgb;

    for (uint k = 0; k < slices; ++k)
    {
        float  depth     = fog_slice_depth(g_frame.fog, (float(k) + 0.5) / float(slices));
        float3 world_pos = g_frame.camera_world_pos + ray * depth;
        float  extinction = fog_density_up(g_frame.fog, g_frame.fog.albedo_density.w,
                                           world_pos.y - g_frame.camera_world_pos.y);
        float3 light = around;
        for (uint i = 0; i < g_frame.num_directional_lights; ++i)
        {
            LightData sun = g_lights[i];
            float power   = sun.intensity * sun.volumetric;
            if (power > 0.0)
            {
                float lit = sun.shadow_index >= 0 ? sun_reaches(world_pos) : 1.0;
                light += sun.color * power * lit * fog_phase(g_frame.fog, dot(dir, normalize(-sun.direction)));
            }
        }
        float     thickness = fog_slice_depth(g_frame.fog, float(k + 1) / float(slices))
                          - fog_slice_depth(g_frame.fog, float(k) / float(slices));
        LightList list      = punctual_lights(world_pos);
        for (uint i = 0; i < list.count; ++i)
        {
            light += lamp_light(punctual_light(list, i), world_pos, dir, 0.5 * thickness);
        }
        g_media[uint3(id.xy, k)] = float4(light * g_frame.fog.albedo_density.rgb * extinction, extinction);
    }
}

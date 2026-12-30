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

// One tap: fog is soft enough without filtering.
float sun_reaches(float3 world_pos)
{
    uint cascade = shadow_cascade(world_pos);
    if (cascade >= g_frame.num_cascades)
    {
        return 1.0;
    }
    ShadowView   view = g_shadow_views[cascade];
    ShadowSample at   = project_shadow(view, world_pos);
    float2       uv   = shadow_atlas_uv(view, at.uv, shadow_atlas_texels(g_shadow_cascades));
    return g_shadow_cascades.SampleCmpLevelZero(g_shadow_sampler, uv, at.depth);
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
            float lit     = sun.shadow_index >= 0 ? sun_reaches(world_pos) : 1.0;
            light += sun.color * sun.intensity * lit * fog_phase(g_frame.fog, dot(dir, normalize(-sun.direction)));
        }
        g_media[uint3(id.xy, k)] = float4(light * g_frame.fog.albedo_density.rgb * extinction, extinction);
    }
}

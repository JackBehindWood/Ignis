#include "modules/atmosphere/Atmosphere.hlsl"
#include "modules/atmosphere/Fog.hlsl"

struct SkyCamera
{
    float4 right;
    float4 up;
    float4 forward;
    float4 scale;
};

ConstantBuffer<SkyCamera>  g_camera        : register(b0, space1);
ConstantBuffer<Atmosphere> g_air           : register(b0, space2);
Texture2D<float4>          g_sky_view      : register(t0);
Texture2D<float4>          g_transmittance : register(t1);
TextureCube<float4>        g_irradiance    : register(t2);
Texture3D<float4>          g_fog_volume : register(t3);
ConstantBuffer<Fog>        g_fog           : register(b0, space3);
SamplerState               g_ibl_sampler   : register(s0);

struct VSOut
{
    float4 pos : SV_POSITION;
    float2 ndc : TEXCOORD;
};

VSOut VSMain(uint vid : SV_VertexID)
{
    float2 uv = float2((vid << 1) & 2, vid & 2);
    VSOut  o;
    o.ndc = uv * float2(2.0, -2.0) + float2(-1.0, 1.0);
    // The far plane: behind everything the depth pre-pass wrote.
    o.pos = float4(o.ndc, 0.0, 1.0);
    return o;
}

float4 PSMain(VSOut input) : SV_TARGET
{
    float3 ray       = g_camera.forward.xyz + g_camera.right.xyz * input.ndc.x + g_camera.up.xyz * input.ndc.y;
    float  per_depth = length(ray);
    float3 dir       = ray / per_depth;
    float3 colour = sky_view_radiance(g_air, g_sky_view, g_ibl_sampler, dir);

    // The sun's disc: its illuminance spread over the solid angle it covers.
    float cos_radius = cos(g_air.sun_angular_radius);
    float r          = camera_radius(g_air);
    if (cos_radius < 1.0 && dot(dir, g_air.sun_direction) >= cos_radius && !hits_ground(r, dir.y))
    {
        float3 disc = g_air.sun_illuminance / (2.0 * k_pi * (1.0 - cos_radius));
        colour += disc * transmittance_to_sun(g_transmittance, g_ibl_sampler, r, dir.y);
    }
    colour = fog_over_sky(g_fog, colour * g_camera.scale.rgb, dir, input.ndc * float2(0.5, -0.5) + 0.5, per_depth, g_fog_volume,
                                 g_irradiance, g_ibl_sampler);
    // The target is 16 bit float.
    return float4(min(colour, 65000.0), 1.0);
}

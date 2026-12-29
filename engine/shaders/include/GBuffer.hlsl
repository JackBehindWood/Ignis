// What the deferred path stores of a SurfaceData. World position comes from depth; emissive is in scene colour.

#include "Octahedral.hlsl"

struct GBufferOutput
{
    float4 colour : SV_TARGET0;
    float4 albedo_metallic : SV_TARGET1;
    float4 normal_roughness : SV_TARGET2; // alpha: material model, 0 is standard
    float  occlusion : SV_TARGET3;
};

// GB1, which the depth pre-pass also writes for the screen space effects. Alpha 0 is a surface; 1 nothing.
float4 encode_normal_roughness(SurfaceData s)
{
    return float4(oct_encode(s.normal), s.roughness, 0.0);
}

GBufferOutput encode_gbuffer(SurfaceData s, float3 colour)
{
    GBufferOutput o;
    o.colour           = float4(colour, 1.0);
    o.albedo_metallic  = float4(s.albedo, s.metallic);
    o.normal_roughness = encode_normal_roughness(s);
    o.occlusion        = s.occlusion;
    return o;
}

SurfaceData decode_gbuffer(float4 albedo_metallic, float4 normal_roughness, float occlusion, float3 world_pos)
{
    SurfaceData s;
    s.world_pos = world_pos;
    s.normal    = oct_decode(normal_roughness.xy);
    s.albedo    = albedo_metallic.rgb;
    s.emissive  = float3(0.0, 0.0, 0.0);
    s.roughness = normal_roughness.z;
    s.metallic  = albedo_metallic.a;
    s.occlusion = occlusion;
    s.pixel     = uint2(0, 0);
    return s;
}

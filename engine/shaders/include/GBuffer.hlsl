// What the deferred path stores of a SurfaceData. World position comes from depth; emissive is in scene colour.

// Octahedral. Zero sits on a code value of a 10 bit channel, so axis aligned surfaces are exact.
float2 oct_encode(float3 n)
{
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    float2 p = n.xy;
    if (n.z < 0.0)
    {
        p = (1.0 - abs(n.yx)) * select(n.xy >= 0.0, 1.0, -1.0);
    }
    return (p * 511.0 + 512.0) / 1023.0;
}

float3 oct_decode(float2 encoded)
{
    float2 p = (encoded * 1023.0 - 512.0) / 511.0;
    float3 n = float3(p, 1.0 - abs(p.x) - abs(p.y));
    float  t = saturate(-n.z);
    n.xy += select(n.xy >= 0.0, -t, t);
    return normalize(n);
}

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
    return s;
}

// The samples of each pixel as one colour for the temporal pass, weighted so a bright one does not drown the rest.
#ifndef IG_SAMPLES
#define IG_SAMPLES 4
#endif
Texture2DMS<float4> g_hdr : register(t0);

struct ResolveParams
{
    float exposure; // as a factor
};
ConstantBuffer<ResolveParams> g_resolve : register(b0, space10);

float4 VSMain(uint vid : SV_VertexID) : SV_POSITION
{
    float2 uv = float2((vid << 1) & 2, vid & 2);
    return float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float4 PSMain(float4 position : SV_POSITION) : SV_TARGET
{
    float3 sum   = float3(0.0, 0.0, 0.0);
    float  total = 0.0;
    float  alpha = 0.0; // below one only where a capture saw sky
    for (int i = 0; i < IG_SAMPLES; ++i)
    {
        float4 texel  = g_hdr.Load(int2(position.xy), i);
        float3 colour = texel.rgb;
        alpha += texel.a;
        float  weight = 1.0 / (1.0 + dot(colour, float3(0.2126, 0.7152, 0.0722)) * g_resolve.exposure);
        sum += colour * weight;
        total += weight;
    }
    return float4(sum / total, alpha / float(IG_SAMPLES));
}

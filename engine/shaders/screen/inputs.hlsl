// The closest sample of each pixel's depth, and the normal and roughness of that same sample.
#ifndef IG_SAMPLES
#define IG_SAMPLES 4
#endif
Texture2DMS<float>  g_depth : register(t0);
Texture2DMS<float4> g_normal : register(t1);

float4 VSMain(uint vid : SV_VertexID) : SV_POSITION
{
    float2 uv = float2((vid << 1) & 2, vid & 2);
    return float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

struct Output
{
    float4 normal : SV_TARGET0;
    float  depth : SV_Depth;
};

Output PSMain(float4 position : SV_POSITION)
{
    int2  pixel   = int2(position.xy);
    int   closest = 0;
    float depth   = 0.0;
    for (int i = 0; i < IG_SAMPLES; ++i)
    {
        float sample_depth = g_depth.Load(pixel, i);
        if (sample_depth > depth)
        {
            depth   = sample_depth;
            closest = i;
        }
    }

    Output o;
    o.normal = g_normal.Load(pixel, closest);
    o.depth  = depth;
    return o;
}

// The closest sample of each pixel. Depth is reversed, so that is the largest.
#ifndef IG_SAMPLES
#define IG_SAMPLES 4
#endif
Texture2DMS<float> g_depth : register(t0);

float4 VSMain(uint vid : SV_VertexID) : SV_POSITION
{
    float2 uv = float2((vid << 1) & 2, vid & 2);
    return float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float PSMain(float4 position : SV_POSITION) : SV_Depth
{
    float depth = 0.0;
    for (int i = 0; i < IG_SAMPLES; ++i)
    {
        depth = max(depth, g_depth.Load(int2(position.xy), i));
    }
    return depth;
}

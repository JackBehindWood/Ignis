// One sample of each pixel: the closest, or with IG_FARTHEST the farthest. Depth is reversed, so closer is larger.
#ifndef IG_SAMPLES
#define IG_SAMPLES 4
#endif
#ifndef IG_FARTHEST
#define IG_FARTHEST 0
#endif
Texture2DMS<float> g_depth : register(t0);

float4 VSMain(uint vid : SV_VertexID) : SV_POSITION
{
    float2 uv = float2((vid << 1) & 2, vid & 2);
    return float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float PSMain(float4 position : SV_POSITION) : SV_Depth
{
    float depth = IG_FARTHEST ? 1.0 : 0.0;
    for (int i = 0; i < IG_SAMPLES; ++i)
    {
        float sample_depth = g_depth.Load(int2(position.xy), i);
        depth              = IG_FARTHEST ? min(depth, sample_depth) : max(depth, sample_depth);
    }
    return depth;
}

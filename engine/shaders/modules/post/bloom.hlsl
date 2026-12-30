// Bloom as in Jimenez's Call of Duty chain: the image is halved level by level with a 13 tap filter, then each level
// is mixed with a tent filtered copy of the smaller one on the way back up. Nothing is thresholded or added.
#pragma pack_matrix(column_major)

struct BloomParams
{
    float first;    // the level read from the scene's image
    float exposure; // as a factor, for the firefly weights
    float scatter;  // how much of each level comes from the smaller one
    float _pad;
};
ConstantBuffer<BloomParams> g_params : register(b0, space3);
Texture2D<float4> g_source : register(t0); // the larger level on the way down, the smaller one on the way up
Texture2D<float4> g_level  : register(t1); // this size's downsample, on the way up
SamplerState      g_post_sampler : register(s0);

float4 VSMain(uint vid : SV_VertexID) : SV_POSITION
{
    float2 uv = float2((vid << 1) & 2, vid & 2);
    return float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float3 tap(float2 uv)
{
    float3 colour = g_source.SampleLevel(g_post_sampler, uv, 0.0).rgb;
    // One broken pixel would spread over the whole screen.
    return select(or(isnan(colour), isinf(colour)), 0.0, clamp(colour, 0.0, 65000.0));
}

// Karis: a group counts for less the brighter it is, so a single very bright pixel does not flicker.
float group_weight(float3 colour, float weight)
{
    return g_params.first != 0.0 ? weight / (1.0 + g_params.exposure * dot(colour, float3(0.2126, 0.7152, 0.0722)))
                                 : weight;
}

#if !IG_UP
float4 PSMain(float4 position : SV_POSITION) : SV_TARGET
{
    uint width, height;
    g_source.GetDimensions(width, height);
    float2 texel = 1.0 / float2(width, height);
    float2 uv    = position.xy / max(floor(float2(width, height) * 0.5), 1.0);

    float3 a = tap(uv + texel * float2(-2, -2)), b = tap(uv + texel * float2(0, -2));
    float3 c = tap(uv + texel * float2(2, -2)), d = tap(uv + texel * float2(-1, -1));
    float3 e = tap(uv + texel * float2(1, -1)), f = tap(uv + texel * float2(-2, 0));
    float3 g = tap(uv), h = tap(uv + texel * float2(2, 0));
    float3 i = tap(uv + texel * float2(-1, 1)), j = tap(uv + texel * float2(1, 1));
    float3 k = tap(uv + texel * float2(-2, 2)), l = tap(uv + texel * float2(0, 2));
    float3 m = tap(uv + texel * float2(2, 2));

    float3 groups[5] = {(d + e + i + j) * 0.25, (a + b + f + g) * 0.25, (b + c + g + h) * 0.25,
                        (f + g + k + l) * 0.25, (g + h + l + m) * 0.25};
    float  weights[5] = {0.5, 0.125, 0.125, 0.125, 0.125};
    float3 sum        = float3(0.0, 0.0, 0.0);
    float  total      = 0.0;
    for (int n = 0; n < 5; ++n)
    {
        float weight = group_weight(groups[n], weights[n]);
        sum += groups[n] * weight;
        total += weight;
    }
    return float4(sum / total, 1.0);
}

#else
float4 PSMain(float4 position : SV_POSITION) : SV_TARGET
{
    uint width, height, wide, high;
    g_source.GetDimensions(width, height);
    g_level.GetDimensions(wide, high);
    float2 texel = 1.0 / float2(width, height);
    float2 uv    = position.xy / float2(wide, high);

    float3 sum = tap(uv) * 4.0;
    sum += (tap(uv + texel * float2(-1, 0)) + tap(uv + texel * float2(1, 0)) + tap(uv + texel * float2(0, -1)) +
            tap(uv + texel * float2(0, 1))) * 2.0;
    sum += tap(uv + texel * float2(-1, -1)) + tap(uv + texel * float2(1, -1)) + tap(uv + texel * float2(-1, 1)) +
           tap(uv + texel * float2(1, 1));
    float3 level = g_level.Load(int3(position.xy, 0)).rgb;
    return float4(lerp(level, sum / 16.0, g_params.scatter), 1.0);
}
#endif

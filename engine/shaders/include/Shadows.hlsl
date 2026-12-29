Texture2D<float>       g_shadow_cascades : register(t3, space2);
Texture2D<float>       g_shadow_local    : register(t4, space2);
SamplerComparisonState g_shadow_sampler  : register(s2, space2);

static const float k_shadow_texel = 1.0 / 4096.0;

// 3x3 comparisons, each already filtered by the sampler. Returns the lit fraction.
float sample_shadow_view(Texture2D<float> atlas, ShadowView view, float3 world_pos)
{
    float4 clip = mul(view.view_projection, float4(world_pos, 1.0));
    if (clip.w <= 0.0)
    {
        return 1.0;
    }
    float3 ndc = clip.xyz / clip.w;
    float2 uv  = ndc.xy * float2(0.5, -0.5) + 0.5;
    if (any(uv < 0.0) || any(uv > 1.0) || ndc.z > 1.0)
    {
        return 1.0;
    }
    uv = uv * view.atlas_rect.zw + view.atlas_rect.xy;

    float2 low  = view.atlas_rect.xy + 0.5 * k_shadow_texel;
    float2 high = view.atlas_rect.xy + view.atlas_rect.zw - 0.5 * k_shadow_texel;
    float  lit  = 0.0;
    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            float2 at = clamp(uv + float2(x, y) * k_shadow_texel, low, high);
            lit += atlas.SampleCmpLevelZero(g_shadow_sampler, at, ndc.z);
        }
    }
    return lit / 9.0;
}

// The receiver is pushed along its normal by a couple of texels, more at grazing angles.
float3 shadow_receiver(float3 world_pos, float3 N, float3 L, float texel_size)
{
    return world_pos + N * texel_size * (1.0 + 2.0 * (1.0 - saturate(dot(N, L))));
}

uint shadow_cascade(float3 world_pos)
{
    float depth = dot(world_pos - g_frame.camera_world_pos, g_frame.camera_forward);
    for (uint i = 0; i < g_frame.num_cascades; ++i)
    {
        if (depth <= g_frame.cascade_ends[i])
        {
            return i;
        }
    }
    return g_frame.num_cascades;
}

float directional_shadow(int shadow_index, float3 world_pos, float3 N, float3 L)
{
    if (shadow_index < 0)
    {
        return 1.0;
    }
    uint cascade = shadow_cascade(world_pos);
    if (cascade >= g_frame.num_cascades)
    {
        return 1.0;
    }
    ShadowView view = g_shadow_views[cascade];
    return sample_shadow_view(g_shadow_cascades, view, shadow_receiver(world_pos, N, L, view.params.x));
}

float local_shadow(int shadow_index, float3 light_pos, float3 world_pos, float3 N, float3 L)
{
    if (shadow_index < 0)
    {
        return 1.0;
    }
    ShadowView view = g_shadow_views[shadow_index];
    float      size = view.params.x * length(world_pos - light_pos);
    float      lit  = sample_shadow_view(g_shadow_local, view, shadow_receiver(world_pos, N, L, size));
    return lerp(1.0, lit, view.params.z);
}

float point_shadow(int shadow_index, float3 light_pos, float3 world_pos, float3 N, float3 L)
{
    if (shadow_index < 0)
    {
        return 1.0;
    }
    float3 d = world_pos - light_pos;
    float3 a = abs(d);
    int    face;
    if (a.x >= a.y && a.x >= a.z)
    {
        face = d.x > 0.0 ? 0 : 1;
    }
    else if (a.y >= a.z)
    {
        face = d.y > 0.0 ? 2 : 3;
    }
    else
    {
        face = d.z > 0.0 ? 4 : 5;
    }
    return local_shadow(shadow_index + face, light_pos, world_pos, N, L);
}

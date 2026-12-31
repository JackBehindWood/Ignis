#ifndef IG_SHADOWS_HLSL
#define IG_SHADOWS_HLSL

#include "ScreenNoise.hlsl"

Texture2D<float>       g_shadow_cascades : register(t3, space2);
Texture2D<float>       g_shadow_local    : register(t4, space2);
SamplerComparisonState g_shadow_sampler  : register(s2, space2);

struct ShadowSample
{
    float2 uv;    // within the tile
    float  depth; // as stored
};

ShadowSample project_shadow(ShadowView view, float3 world_pos)
{
    float4       clip = mul(view.view_projection, float4(world_pos, 1.0));
    ShadowSample s;
    float3       ndc = clip.xyz / max(clip.w, 1e-5);
    s.uv             = ndc.xy * float2(0.5, -0.5) + 0.5;
    s.depth          = clip.w > 0.0 ? ndc.z : 2.0;
    return s;
}

float shadow_atlas_texels(Texture2D<float> atlas)
{
    float width, height;
    atlas.GetDimensions(width, height);
    return width;
}

// A tap's place in the atlas, kept inside the tile.
float2 shadow_atlas_uv(ShadowView view, float2 uv, float atlas_texels)
{
    float2 low  = view.atlas_rect.xy + 0.5 / atlas_texels;
    float2 high = view.atlas_rect.xy + view.atlas_rect.zw - 0.5 / atlas_texels;
    return clamp(view.atlas_rect.xy + uv * view.atlas_rect.zw, low, high);
}

// Distance along a local light's view axis of a stored depth.
float shadow_view_depth(ShadowView view, float depth)
{
    float near = view.range.x;
    float far  = view.range.y;
    return near * far / (far - depth * (far - near));
}

// What the slot answers with: how much of a view's light reaches a place inside its tile.
float filter_shadow(Texture2D<float> atlas, ShadowView view, ShadowSample at, float3 world_pos, float3 N, uint2 pixel);

// 3x3 comparisons, each already filtered by the sampler.
float shadow_fixed_pcf(Texture2D<float> atlas, ShadowView view, ShadowSample at)
{
    float size  = shadow_atlas_texels(atlas);
    float texel = 1.0 / (view.atlas_rect.z * size);
    float lit   = 0.0;
    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            lit += atlas.SampleCmpLevelZero(g_shadow_sampler, shadow_atlas_uv(view, at.uv + float2(x, y) * texel, size),
                                            at.depth);
        }
    }
    return lit / 9.0;
}

float sample_shadow_view(Texture2D<float> atlas, ShadowView view, float3 world_pos, float3 N, uint2 pixel)
{
    ShadowSample at = project_shadow(view, world_pos);
    if (any(at.uv < 0.0) || any(at.uv > 1.0) || at.depth > 1.0)
    {
        return 1.0;
    }
    return filter_shadow(atlas, view, at, world_pos, N, pixel);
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

float cascade_shadow(uint cascade, float3 world_pos, float3 N, float3 L, uint2 pixel)
{
    ShadowView view = g_shadow_views[cascade];
    return sample_shadow_view(g_shadow_cascades, view, shadow_receiver(world_pos, N, L, view.params.x), N, pixel);
}

// Whether the widest filter around a position would leave the cascade's tile.
bool near_cascade_edge(uint cascade, float3 world_pos)
{
    ShadowView view   = g_shadow_views[cascade];
    float2     uv     = project_shadow(view, world_pos).uv;
    float      margin = view.params.w / (view.atlas_rect.z * shadow_atlas_texels(g_shadow_cascades));
    return any(uv < margin) || any(uv > 1.0 - margin);
}

// One tap, for a point in the air: no surface to bias against, and fog too soft to show the edge.
float shadow_tap(Texture2D<float> atlas, int index, float3 world_pos)
{
    ShadowView   view = g_shadow_views[index];
    ShadowSample at   = project_shadow(view, world_pos);
    float2       uv   = shadow_atlas_uv(view, at.uv, shadow_atlas_texels(atlas));
    return atlas.SampleCmpLevelZero(g_shadow_sampler, uv, at.depth);
}

// The slot's filter, and its directional_shadow over the cascades above.
#include "slots/Shadow.hlsl"

// The slot's: true when the view's shadow is in pages.
bool paged_local_shadow(uint view, float3 world_pos, float3 N, float source, uint2 pixel, out float lit);

float local_shadow(int shadow_index, float3 light_pos, float3 world_pos, float3 N, float3 L, uint2 pixel)
{
    if (shadow_index < 0)
    {
        return 1.0;
    }
    ShadowView view = g_shadow_views[shadow_index];
    float      paged;
    if (paged_local_shadow(uint(shadow_index), world_pos, N, view.range.z, pixel, paged))
    {
        return lerp(1.0, paged, view.params.z);
    }
    float      size = view.params.x * length(world_pos - light_pos);
    float lit = sample_shadow_view(g_shadow_local, view, shadow_receiver(world_pos, N, L, size), N, pixel);
    return lerp(1.0, lit, view.params.z);
}

// The face of a point light's cube that looks along `d`.
int cube_face(float3 d)
{
    float3 a = abs(d);
    if (a.x >= a.y && a.x >= a.z)
    {
        return d.x > 0.0 ? 0 : 1;
    }
    if (a.y >= a.z)
    {
        return d.y > 0.0 ? 2 : 3;
    }
    return d.z > 0.0 ? 4 : 5;
}

float point_shadow(int shadow_index, float3 light_pos, float3 world_pos, float3 N, float3 L, uint2 pixel)
{
    if (shadow_index < 0)
    {
        return 1.0;
    }
    int face = cube_face(world_pos - light_pos);
    return local_shadow(shadow_index + face, light_pos, world_pos, N, L, pixel);
}

#endif

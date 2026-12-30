#ifndef IG_SHADOWS_HLSL
#define IG_SHADOWS_HLSL

#include "ScreenNoise.hlsl"

Texture2D<float>       g_shadow_cascades : register(t3, space2);
Texture2D<float>       g_shadow_local    : register(t4, space2);
SamplerComparisonState g_shadow_sampler  : register(s2, space2);

// How far behind the receiver, in metres, a sun blocker is still searched for at full width.
static const float k_sun_search_distance = 30.0;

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

// How the receiver's stored depth changes over the tile, from its plane.
float2 receiver_gradient(ShadowView view, float3 world_pos, float3 N, ShadowSample centre)
{
    float3       T    = normalize(cross(N, abs(N.y) < 0.99 ? float3(0, 1, 0) : float3(1, 0, 0)));
    float3       B    = cross(N, T);
    ShadowSample a    = project_shadow(view, world_pos + T * 0.01);
    ShadowSample b    = project_shadow(view, world_pos + B * 0.01);
    float3       da   = float3(a.uv - centre.uv, a.depth - centre.depth);
    float3       db   = float3(b.uv - centre.uv, b.depth - centre.depth);
    float        det  = da.x * db.y - da.y * db.x;
    if (abs(det) < 1e-14)
    {
        return float2(0, 0);
    }
    return float2(da.z * db.y - da.y * db.z, da.x * db.z - da.z * db.x) / det;
}

// The receiver plane's depth change to where a tap landed, in texels from the centre, which the tile's edge may have
// moved.
float tap_bias(ShadowView view, ShadowSample at, float2 uv, float2 gradient, float tile, float steepest)
{
    float2 offset = ((uv - view.atlas_rect.xy) / view.atlas_rect.zw - at.uv) * tile;
    return clamp(dot(gradient, offset), -steepest * length(offset), steepest * length(offset));
}

// Evenly spread over a disc, turned by `phi`.
float2 disc_tap(uint i, uint count, float phi)
{
    float radius = sqrt((float(i) + 0.5) / float(count));
    float angle  = float(i) * 2.39996323 + phi;
    return radius * float2(cos(angle), sin(angle));
}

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

// Percentage closer soft shadows: the blockers found say how wide to filter. params: texel size in world units (at
// distance one for a perspective view), perspective, fade, widest filter in texels. range: near, far, the source's
// radius (for the sun, the tangent of its angular radius), the depth range of the sun's view in world units.
float sample_shadow_view(Texture2D<float> atlas, ShadowView view, float3 world_pos, float3 N, uint2 pixel)
{
    ShadowSample at = project_shadow(view, world_pos);
    if (any(at.uv < 0.0) || any(at.uv > 1.0) || at.depth > 1.0)
    {
        return 1.0;
    }
    if (g_frame.shadow_quality == 0u)
    {
        return shadow_fixed_pcf(atlas, view, at);
    }
    bool perspective = view.params.y != 0.0;
    bool ultra       = g_frame.shadow_quality > 1u;
    // A rectangle's wide filter needs more taps, and Ultra gives the sun's them too.
    bool wide        = view.params.w > 24.0 && (perspective || ultra);
    uint searches    = wide ? (ultra ? 24u : 12u) : (ultra ? 16u : 8u);
    uint taps        = wide ? (ultra ? 48u : 16u) : (ultra ? 32u : 12u);

    float atlas_texels = shadow_atlas_texels(atlas);
    float tile         = view.atlas_rect.z * atlas_texels;
    float widest    = view.params.w;
    float source    = view.range.z;
    float receiver  = perspective ? shadow_view_depth(view, at.depth) : 0.0;
    float texel     = perspective ? view.params.x * receiver : view.params.x;
    float per_world = perspective ? view.range.x * view.range.y / ((view.range.y - view.range.x) * receiver * receiver)
                                  : 1.0 / view.range.w;
    // A receiver seen edge on would otherwise be given an unbounded slope.
    float  steepest = 16.0 * texel * per_world;
    float2 gradient = receiver_gradient(view, world_pos, N, at) / tile;
    float  phi      = noise_of(pixel, g_frame.shadow_frame).x * 6.28318530718;

    float search  = clamp((perspective ? source : k_sun_search_distance * source) / texel, 1.5, widest);
    float blocked = 0.0;
    float found   = 0.0;
    for (uint i = 0; i < searches; ++i)
    {
        float2 uv    = shadow_atlas_uv(view, at.uv + disc_tap(i, searches, phi) * search / tile, atlas_texels);
        float  bias  = tap_bias(view, at, uv, gradient, tile, steepest);
        float  depth = atlas.Load(int3(uv * atlas_texels, 0));
        if (depth < at.depth + bias)
        {
            blocked += perspective ? shadow_view_depth(view, depth) : depth;
            found += 1.0;
        }
    }
    if (found == 0.0)
    {
        return 1.0;
    }
    blocked /= found;
    float width = perspective ? source * max(receiver - blocked, 0.0) / blocked
                              : source * max(at.depth - blocked, 0.0) * view.range.w;
    float radius = clamp(width / texel, 1.0, widest);

    float lit = 0.0;
    for (uint i = 0; i < taps; ++i)
    {
        float2 uv = shadow_atlas_uv(view, at.uv + disc_tap(i, taps, phi) * radius / tile, atlas_texels);
        lit += atlas.SampleCmpLevelZero(g_shadow_sampler, uv,
                                        at.depth + tap_bias(view, at, uv, gradient, tile, steepest));
    }
    return lit / float(taps);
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

float directional_shadow(int shadow_index, float3 world_pos, float3 N, float3 L, uint2 pixel)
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
    uint last = g_frame.num_cascades - 1u;
    if (cascade < last && near_cascade_edge(cascade, world_pos))
    {
        ++cascade;
    }
    float depth = dot(world_pos - g_frame.camera_world_pos, g_frame.camera_forward);
    float lit   = cascade_shadow(cascade, world_pos, N, L, pixel);

    float end   = g_frame.cascade_ends[cascade];
    float start = cascade > 0u ? g_frame.cascade_ends[cascade - 1u] : 0.0;
    // The last tenth of a cascade crosses into the next, and the last tenth of the distance out of shadow.
    float band  = (cascade < last ? end - start : end) * 0.1;
    float cross = saturate((depth - end) / max(band, 1e-4) + 1.0);
    if (cross > 0.0)
    {
        float next = 1.0;
        if (cascade < last)
        {
            next = cascade_shadow(cascade + 1u, world_pos, N, L, pixel);
        }
        lit = lerp(lit, next, cross);
    }
    return lit;
}

float local_shadow(int shadow_index, float3 light_pos, float3 world_pos, float3 N, float3 L, uint2 pixel)
{
    if (shadow_index < 0)
    {
        return 1.0;
    }
    ShadowView view = g_shadow_views[shadow_index];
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

// One tap, for a point in the air: no surface to bias against, and fog too soft to show the edge.
float shadow_tap(Texture2D<float> atlas, int index, float3 world_pos)
{
    ShadowView   view = g_shadow_views[index];
    ShadowSample at   = project_shadow(view, world_pos);
    float2       uv   = shadow_atlas_uv(view, at.uv, shadow_atlas_texels(atlas));
    return atlas.SampleCmpLevelZero(g_shadow_sampler, uv, at.depth);
}

#endif

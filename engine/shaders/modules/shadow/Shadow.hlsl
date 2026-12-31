// Soft shadows that harden towards their caster, and cascades that blend.
// How far behind the receiver, in metres, a sun blocker is still searched for at full width.
static const float k_sun_search_distance = 30.0;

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

#include "modules/shadow/virtual/Lookup.hlsl"

// Percentage closer soft shadows: the blockers found say how wide to filter. params: texel size in world units (at
// distance one for a perspective view), perspective, fade, widest filter in texels. range: near, far, the source's
// radius (for the sun, the tangent of its angular radius), the depth range of the sun's view in world units.
float filter_shadow(Texture2D<float> atlas, ShadowView view, ShadowSample at, float3 world_pos, float3 N, uint2 pixel)
{
    if (g_frame.shadow_quality == 0u)
    {
        return shadow_fixed_pcf(atlas, view, at);
    }
    bool perspective = view.params.y != 0.0;
    bool ultra       = g_frame.shadow_quality > 1u;
    // A rectangle's wide filter needs more taps, and Ultra gives the sun's them too.
    bool wide        = view.params.w > 24.0 && (perspective || ultra);
    // Accumulation averages the turning noise, so High can take fewer taps under it.
    bool accumulating = g_frame.shadow_frame != 0u;
    uint searches     = wide ? (ultra ? 24u : accumulating ? 8u : 12u) : (ultra ? 16u : accumulating ? 6u : 8u);
    uint taps         = wide ? (ultra ? 48u : accumulating ? 12u : 16u) : (ultra ? 32u : accumulating ? 8u : 12u);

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

float directional_shadow(int shadow_index, float3 world_pos, float3 N, float3 L, uint2 pixel)
{
    if (shadow_index < 0)
    {
        return 1.0;
    }
    if (vsm_enabled())
    {
        float footprint = vsm_footprint(world_pos);
        return vsm_sun(world_pos, N, g_shadow_views[0].range.z, footprint, pixel);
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

Texture2D<float2>   g_contact         : register(t15, space2); // sun past what is on screen, its view depth; 1x1: none

// How much of the sun the march on screen lets through; all of it where none was made for this surface.
float contact_visibility(float3 world_pos, uint2 pixel)
{
    uint2 size;
    g_contact.GetDimensions(size.x, size.y);
    if (size.x <= 1)
    {
        return 1.0;
    }
    // Made at half size: the four texels around the pixel that are of this surface, by nearness. At a silhouette none
    // may be, and then nothing is shown.
    float depth = dot(g_frame.cluster_depth_plane.xyz, world_pos) + g_frame.cluster_depth_plane.w;
    float2 at     = float2(pixel) * 0.5 - 0.25;
    int2   first  = int2(floor(at));
    float2 along  = at - float2(first);
    float  sum    = 0.0;
    float  weight = 0.0;
    for (uint i = 0; i < 4; ++i)
    {
        int2   corner = int2(i & 1, i >> 1);
        float2 found  = g_contact.Load(int3(clamp(first + corner, int2(0, 0), int2(size) - 1), 0));
        float2 near_  = lerp(1.0 - along, along, float2(corner));
        float  w      = abs(found.y - depth) < 0.02 * depth ? near_.x * near_.y + 1e-3 : 0.0;
        sum += found.x * w;
        weight += w;
    }
    return weight > 0.0 ? sum / weight : 1.0;
}

float sun_visibility_in_air(uint cascade, float3 world_pos)
{
    if (vsm_enabled())
    {
        return vsm_tap(VSM_SUN_BASE, world_pos);
    }
    return cascade < g_frame.num_cascades ? shadow_tap(g_shadow_cascades, cascade, world_pos) : 1.0;
}

float local_visibility_in_air(int index, float3 world_pos)
{
    float lit;
    if (vsm_enabled())
    {
        uint slot = g_vsm_header[8u + uint(index)];
        lit       = slot == 0xFFFFFFFF ? 1.0 : vsm_tap(slot, world_pos);
    }
    else
    {
        lit = shadow_tap(g_shadow_local, index, world_pos);
    }
    return lerp(1.0, lit, g_shadow_views[index].params.z);
}

bool paged_local_shadow(uint view, float3 world_pos, float3 N, float source, uint2 pixel, out float lit)
{
    lit = 1.0;
    if (!vsm_enabled())
    {
        return false;
    }
    lit = vsm_local(view, world_pos, N, source, vsm_footprint(world_pos), pixel);
    return true;
}

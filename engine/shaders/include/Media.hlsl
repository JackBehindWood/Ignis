// Everything in the air between the camera and a surface. Include Bindings.hlsl first.
#ifndef IG_MEDIA_HLSL
#define IG_MEDIA_HLSL

Texture3D<float4> g_aerial_scattering    : register(t16, space2); // for a sun of one
Texture3D<float4> g_aerial_transmittance : register(t17, space2);

struct Media
{
    float3 transmittance;
    float3 inscatter; // pre-exposed
};

// Where a volume is read for a point, and how much of its first slice lies before the point.
float3 aerial_coordinate(float3 world_pos, out float near_fraction)
{
    uint width, height, slices;
    g_aerial_transmittance.GetDimensions(width, height, slices);

    float4 clip = mul(g_frame.cluster_view_projection, float4(world_pos, 1.0));
    float2 uv   = clip.xy / max(clip.w, 1e-5) * float2(0.5, -0.5) + 0.5;
    float  t    = saturate(length(world_pos - g_frame.camera_world_pos) * g_frame.aerial_inverse_range)
              * float(slices);
    near_fraction = saturate(t);
    // Slice k holds what lies up to (k + 1) slices out; the outer columns lie on the edges of the screen.
    float2 size = float2(width, height);
    return float3(saturate(uv) * (size - 1.0) / size + 0.5 / size, (max(t, 1.0) - 0.5) / float(slices));
}

// The term views show the surface alone.
bool fog_shows()
{
    return g_frame.fog.albedo_density.w > 0.0 && g_frame.debug_mode == DEBUG_MODE_NONE;
}

// Optical depth of the fog between the camera and a point, and the way to it.
float fog_to_point(float3 world_pos, out float3 dir)
{
    float3 to     = world_pos - g_frame.camera_world_pos;
    float  length_ = length(to);
    dir           = to / max(length_, 1e-5);
    float start   = g_frame.fog.sun_light_start.w;
    float density = fog_density_up(g_frame.fog, g_frame.fog.albedo_density.w, dir.y * start);
    return fog_depth(g_frame.fog, density, dir.y, max(length_ - start, 0.0));
}

float3 media_transmittance(float3 world_pos)
{
    float3 through = float3(1.0, 1.0, 1.0);
    if (g_frame.aerial_inverse_range > 0.0)
    {
        float  near_fraction;
        float3 at = aerial_coordinate(world_pos, near_fraction);
        through   = lerp(through, g_aerial_transmittance.SampleLevel(g_ibl_sampler, at, 0.0).rgb, near_fraction);
    }
    if (fog_shows())
    {
        float3 dir;
        through *= exp(-fog_to_point(world_pos, dir));
    }
    return through;
}

Media media_to(float3 world_pos)
{
    Media media;
    media.transmittance = float3(1.0, 1.0, 1.0);
    media.inscatter     = float3(0.0, 0.0, 0.0);
    if (g_frame.aerial_inverse_range > 0.0)
    {
        float  near_fraction;
        float3 at           = aerial_coordinate(world_pos, near_fraction);
        media.transmittance = lerp(media.transmittance,
                                   g_aerial_transmittance.SampleLevel(g_ibl_sampler, at, 0.0).rgb, near_fraction);
        media.inscatter = g_aerial_scattering.SampleLevel(g_ibl_sampler, at, 0.0).rgb * near_fraction
                          * g_frame.sky_scale;
    }
    // The fog lies in front of the air.
    if (fog_shows())
    {
        float3  dir;
        float   depth = fog_to_point(world_pos, dir);
        FogPath fog   = fog_path(g_frame.fog, depth, dir, g_irradiance_cube, g_ibl_sampler);
        media.transmittance *= fog.transmittance;
        media.inscatter = media.inscatter * fog.transmittance + fog.inscatter;
    }
    return media;
}

// Sky light arriving at a surface from `dir`, through the fog above and around it.
float3 fog_over_sky_light(float3 radiance, float3 world_pos, float3 dir)
{
    if (!fog_shows())
    {
        return radiance;
    }
    float density = fog_density_up(g_frame.fog, g_frame.fog.albedo_density.w,
                                   world_pos.y - g_frame.camera_world_pos.y);
    // Level with the ground or below it, the sky's picture stands for what is near the horizon.
    FogPath fog = fog_path(g_frame.fog, fog_depth_endless(g_frame.fog, density, max(dir.y, 0.05)), dir,
                           g_irradiance_cube, g_ibl_sampler);
    return radiance * fog.transmittance + fog.inscatter;
}

// The light leaving a surface, as the camera receives it.
float3 apply_media(float3 colour, float3 world_pos)
{
    Media media = media_to(world_pos);
    return colour * media.transmittance + media.inscatter;
}

#endif

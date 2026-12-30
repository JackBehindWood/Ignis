// Everything in the air between the camera and a surface. Include Bindings.hlsl first.
#ifndef IG_MEDIA_HLSL
#define IG_MEDIA_HLSL

Texture3D<float4> g_aerial_scattering    : register(t16, space2); // for a sun of one
Texture3D<float4> g_aerial_transmittance : register(t17, space2);
Texture3D<float4> g_fog_volume           : register(t18, space2); // light by depth, transmittance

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
    return g_frame.fog.albedo_density.w > 0.0 && (g_frame.debug_mode == DEBUG_MODE_NONE || g_frame.debug_mode == DEBUG_MODE_FOG);
}

// The fog between the camera and a point: the froxels as far as they reach, and the closed form past them.
FogPath fog_to_point(float3 world_pos, bool lit)
{
    float3 to      = world_pos - g_frame.camera_world_pos;
    float  length_ = length(to);
    float3 dir     = to / max(length_, 1e-5);
    float  depth   = dot(to, g_frame.camera_forward);
    float  from    = g_frame.fog.sun_light_start.w;
    FogPath path;
    path.transmittance = 1.0;
    path.inscatter     = float3(0.0, 0.0, 0.0);
    float reach        = g_frame.fog.volume.x;
    if (reach > 0.0)
    {
        float4 clip  = mul(g_frame.cluster_view_projection, float4(world_pos, 1.0));
        float2 uv    = clip.xy / max(clip.w, 1e-5) * float2(0.5, -0.5) + 0.5;
        float4 near_ = fog_froxels(g_frame.fog, g_fog_volume, g_ibl_sampler, uv, min(depth, reach));
        path.transmittance = near_.a;
        path.inscatter     = near_.rgb;
        from               = max(from, reach * length_ / max(depth, 1e-5));
    }
    if (length_ <= from || (reach > 0.0 && depth <= reach))
    {
        return path;
    }
    float density = fog_density_up(g_frame.fog, g_frame.fog.albedo_density.w, dir.y * from);
    float along   = fog_depth(g_frame.fog, density, dir.y, length_ - from);
    if (!lit)
    {
        path.transmittance *= exp(-along);
        return path;
    }
    FogPath far_ = fog_path(g_frame.fog, along, dir, g_irradiance_cube, g_ibl_sampler);
    path.inscatter += path.transmittance * far_.inscatter;
    path.transmittance *= far_.transmittance;
    return path;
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
        through *= fog_to_point(world_pos, false).transmittance;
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
        FogPath fog = fog_to_point(world_pos, true);
        media.transmittance *= fog.transmittance;
        media.inscatter = media.inscatter * fog.transmittance + fog.inscatter;
    }
    return media;
}

// A colour of the lit frame as it left the surface, before the air and fog it was seen through.
float3 remove_media(float3 colour, float3 world_pos)
{
    Media media = media_to(world_pos);
    // Past this the fog holds too little of the surface to give it back.
    return max(colour - media.inscatter, 0.0) / max(media.transmittance, 0.05);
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

// Clear air: what there is without a module.
float3 media_transmittance(float3 world_pos)
{
    return float3(1.0, 1.0, 1.0);
}

Media media_to(float3 world_pos)
{
    Media media;
    media.transmittance = float3(1.0, 1.0, 1.0);
    media.inscatter     = float3(0.0, 0.0, 0.0);
    return media;
}

float3 remove_media(float3 colour, float3 world_pos)
{
    return colour;
}

float3 fog_over_sky_light(float3 radiance, float3 world_pos, float3 dir)
{
    return radiance;
}

float3 fog_glow(float3 world_pos)
{
    return float3(0.0, 0.0, 0.0);
}

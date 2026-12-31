// Without a module nothing is known of the light around a point but the environment.
float3 world_irradiance(float3 world_pos, float3 N, float3 bent, float3 V, uint2 pixel, float3 sky)
{
    return sky;
}

float4 local_reflection(float3 world_pos, float3 R, float roughness)
{
    return float4(0.0, 0.0, 0.0, 0.0);
}

float4 world_light_debug(float3 world_pos, float3 N)
{
    return float4(0.0, 0.0, 0.0, 0.0);
}

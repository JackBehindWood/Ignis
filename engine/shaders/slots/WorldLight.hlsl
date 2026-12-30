// Without a module nothing is known of the light around a point but the environment.
float4 local_reflection(float3 world_pos, float3 R, float roughness)
{
    return float4(0.0, 0.0, 0.0, 0.0);
}

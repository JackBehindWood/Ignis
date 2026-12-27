// Panorama coordinates for a world direction: u grows to the viewer's right in the left-handed world.
float2 equirect_uv(float3 dir)
{
    float phi   = atan2(dir.z, -dir.x);
    float theta = asin(clamp(dir.y, -1.0, 1.0));
    return float2(phi / (2.0 * 3.14159265) + 0.5, 0.5 - theta / 3.14159265);
}

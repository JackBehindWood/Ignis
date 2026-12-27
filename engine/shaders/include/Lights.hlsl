// Inverse square, windowed so that it reaches zero at the radius (glTF KHR_lights_punctual).
float distance_attenuation(float distance, float radius)
{
    float x      = distance / max(radius, 1e-4);
    float window = saturate(1.0 - x * x * x * x);
    return window * window / max(distance * distance, 1e-4);
}

// angle_scale and angle_offset are derived from the cone angles on the CPU.
float cone_attenuation(float3 spot_direction, float3 to_light, float angle_scale, float angle_offset)
{
    float a = saturate(dot(spot_direction, -to_light) * angle_scale + angle_offset);
    return a * a;
}

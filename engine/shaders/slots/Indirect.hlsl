// Without a module nothing is known beyond the environment.
ScreenLight screen_light(float3 world_pos, float3 normal, uint2 pixel_of)
{
    ScreenLight light;
    light.gi               = false;
    light.direct_occlusion = 0.0;
    light.found      = false;
    light.visibility = 1.0;
    light.bent       = normal;
    light.bounce     = float3(0.0, 0.0, 0.0);
    light.reflected  = float4(0.0, 0.0, 0.0, 0.0);
    return light;
}

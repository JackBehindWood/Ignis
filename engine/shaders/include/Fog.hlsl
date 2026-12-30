// Height fog in closed form, for what lies beyond any volume and for the sky.
#ifndef IG_FOG_HLSL
#define IG_FOG_HLSL

struct Fog
{
    float4 albedo_density;        // w: the density at the camera's height
    float4 sun_direction_falloff; // towards the sun
    float4 sun_light_start;       // pre-exposed
    float4 ambient_anisotropy;    // the sky's maps to the light the fog gets from them
};

struct FogPath
{
    float  transmittance;
    float3 inscatter; // pre-exposed
};

float fog_density_up(Fog fog, float density, float rise)
{
    return density * exp(clamp(-fog.sun_direction_falloff.w * rise, -80.0, 80.0));
}

// Optical depth over `length` metres climbing `slope` a metre from where the density is `density`.
float fog_depth(Fog fog, float density, float slope, float length_)
{
    float x = max(fog.sun_direction_falloff.w * slope * length_, -80.0);
    float f = abs(x) < 1e-3 ? 1.0 - 0.5 * x : (1.0 - exp(-x)) / x;
    return density * length_ * f;
}

// The same with no end to the ray; fog that does not thin upwards hides whatever lies that way.
float fog_depth_endless(Fog fog, float density, float slope)
{
    float thinning = fog.sun_direction_falloff.w * slope;
    if (density <= 0.0)
    {
        return 0.0;
    }
    return thinning > 1e-6 ? density / thinning : 1e6;
}

// What lies along a ray of this optical depth, lit by the sun and by the sky around.
FogPath fog_path(Fog fog, float depth, float3 dir, TextureCube<float4> irradiance, SamplerState samp)
{
    FogPath path;
    path.transmittance = exp(-depth);
    float  g     = fog.ambient_anisotropy.w;
    float  d     = max(1.0 + g * g - 2.0 * g * dot(dir, fog.sun_direction_falloff.xyz), 1e-4);
    float  phase = (1.0 - g * g) / (4.0 * 3.14159265 * d * sqrt(d));
    float3 around = 0.5 * (irradiance.SampleLevel(samp, float3(0.0, 1.0, 0.0), 0.0).rgb
                           + irradiance.SampleLevel(samp, float3(0.0, -1.0, 0.0), 0.0).rgb);
    path.inscatter = fog.albedo_density.rgb
                     * (fog.sun_light_start.rgb * phase + around * fog.ambient_anisotropy.rgb)
                     * (1.0 - path.transmittance);
    return path;
}

// A sky seen along `dir` from the camera.
float3 fog_over_sky(Fog fog, float3 colour, float3 dir, TextureCube<float4> irradiance, SamplerState samp)
{
    if (fog.albedo_density.w <= 0.0)
    {
        return colour;
    }
    float   density = fog_density_up(fog, fog.albedo_density.w, dir.y * fog.sun_light_start.w);
    FogPath path    = fog_path(fog, fog_depth_endless(fog, density, dir.y), dir, irradiance, samp);
    return colour * path.transmittance + path.inscatter;
}

#endif

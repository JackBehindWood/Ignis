// Height fog in closed form, for what lies beyond any volume and for the sky.
#ifndef IG_FOG_HLSL
#define IG_FOG_HLSL

struct Fog
{
    float4 albedo_density;        // w: the density at the camera's height
    float4 sun_direction_falloff; // towards the sun
    float4 sun_light_start;       // pre-exposed
    float4 ambient_anisotropy;    // the sky's maps to the light the fog gets from them
    float4 volume;                // x: view depth the froxels reach, zero without; yz: screen uv to theirs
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

// Slices lie closer together near the camera: view depth at a fraction of the way through them.
float fog_slice_depth(Fog fog, float fraction)
{
    return fog.volume.x * (exp2(6.0 * fraction) - 1.0) / 63.0;
}

float fog_slice_fraction(Fog fog, float depth)
{
    return log2(1.0 + max(depth, 0.0) * 63.0 / fog.volume.x) / 6.0;
}

float fog_phase(Fog fog, float cos_theta)
{
    float g = fog.ambient_anisotropy.w;
    float d = max(1.0 + g * g - 2.0 * g * cos_theta, 1e-4);
    return (1.0 - g * g) / (4.0 * 3.14159265 * d * sqrt(d));
}

// The sky's light from all round, per unit of the maps.
float3 fog_around(TextureCube<float4> irradiance, SamplerState samp)
{
    return 0.5 * (irradiance.SampleLevel(samp, float3(0.0, 1.0, 0.0), 0.0).rgb
                  + irradiance.SampleLevel(samp, float3(0.0, -1.0, 0.0), 0.0).rgb);
}

// The froxels' light and transmittance (a) up to a view depth. `uv` is where on screen.
float4 fog_froxels(Fog fog, Texture3D<float4> volume, SamplerState samp, float2 uv, float depth)
{
    uint width, height, slices;
    volume.GetDimensions(width, height, slices);
    float  t    = saturate(fog_slice_fraction(fog, depth)) * float(slices);
    float2 half_ = 0.5 / float2(width, height);
    // Slice k holds what lies up to its far side.
    float3 at = float3(clamp(uv * fog.volume.yz, half_, 1.0 - half_), (max(t, 1.0) - 0.5) / float(slices));
    return lerp(float4(0.0, 0.0, 0.0, 1.0), volume.SampleLevel(samp, at, 0.0), saturate(t));
}

// What lies along a ray of this optical depth, lit by the sun and by the sky around.
FogPath fog_path(Fog fog, float depth, float3 dir, TextureCube<float4> irradiance, SamplerState samp)
{
    FogPath path;
    path.transmittance = exp(-depth);
    float  phase = fog_phase(fog, dot(dir, fog.sun_direction_falloff.xyz));
    path.inscatter = fog.albedo_density.rgb
                     * (fog.sun_light_start.rgb * phase + fog_around(irradiance, samp) * fog.ambient_anisotropy.rgb)
                     * (1.0 - path.transmittance);
    return path;
}

// A sky seen along `dir` from the camera, at `uv` on screen; `per_depth` is metres of the ray per metre of view depth.
float3 fog_over_sky(Fog fog, float3 colour, float3 dir, float2 uv, float per_depth, Texture3D<float4> volume,
                    TextureCube<float4> irradiance, SamplerState samp)
{
    if (fog.albedo_density.w <= 0.0)
    {
        return colour;
    }
    float   from    = max(fog.volume.x * per_depth, fog.sun_light_start.w);
    float   density = fog_density_up(fog, fog.albedo_density.w, dir.y * from);
    FogPath path    = fog_path(fog, fog_depth_endless(fog, density, dir.y), dir, irradiance, samp);
    colour          = colour * path.transmittance + path.inscatter;
    if (fog.volume.x > 0.0)
    {
        float4 near_ = fog_froxels(fog, volume, samp, uv, fog.volume.x);
        colour       = colour * near_.a + near_.rgb;
    }
    return colour;
}

#endif

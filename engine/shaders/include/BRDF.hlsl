static const float PI = 3.14159265358979323846;

float D_GGX(float NdotH, float a2)
{
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / max(PI * denom * denom, 1e-12);
}

// Height-correlated Smith, including the 1 / (4 NdotV NdotL) term. a2 = roughness^4.
float V_SmithGGXCorrelated(float NdotV, float NdotL, float a2)
{
    float lambda_v = NdotL * sqrt(NdotV * NdotV * (1.0 - a2) + a2);
    float lambda_l = NdotV * sqrt(NdotL * NdotL * (1.0 - a2) + a2);
    return 0.5 / max(lambda_v + lambda_l, 1e-5);
}

float3 F_Schlick(float VdotH, float3 F0)
{
    return F0 + (1.0 - F0) * pow(saturate(1.0 - VdotH), 5.0);
}

float3 F_SchlickRoughness(float NdotV, float3 F0, float roughness)
{
    float3 r = max((float3)(1.0 - roughness), F0);
    return F0 + (r - F0) * pow(saturate(1.0 - NdotV), 5.0);
}

// Specular anti-aliasing (Tokuyoshi and Kaplanyan): widens the lobe by how much the normal turns across a pixel.
float filter_roughness(float3 normal, float roughness)
{
    float3 du       = ddx(normal);
    float3 dv       = ddy(normal);
    float  variance = 0.25 * (dot(du, du) + dot(dv, dv));
    float  kernel   = min(2.0 * variance, 0.18);
    float  alpha    = roughness * roughness;
    return sqrt(sqrt(saturate(alpha * alpha + kernel)));
}

// Returns the energy single scattering loses between microfacets (as Filament does). dfg: the split-sum table.
float3 energy_compensation(float3 F0, float2 dfg)
{
    float kept = dfg.x + dfg.y;
    return kept > 1e-3 ? 1.0 + F0 * (1.0 / kept - 1.0) : float3(1.0, 1.0, 1.0);
}

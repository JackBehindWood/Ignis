#ifndef IG_RAY_TRACING_HLSL
#define IG_RAY_TRACING_HLSL

// GRIRay and GRIRayHit, and the scene tables a hit points into.
struct Ray
{
    float3 origin;
    float  t_min;
    float3 direction;
    float  t_max;
};

struct Hit
{
    float  t;
    uint   instance;
    uint   primitive;
    uint   front_face;
    float2 barycentric;
    float2 pad;
};

struct RayInstance // GPUInstanceData
{
    float4x4 world;
    uint     material;
    uint     first_index;
    int      base_vertex;
    uint     pad;
};

struct RayMaterial
{
    float4 albedo;
    float4 emissive;
    uint   albedo_tex;
    uint   normal_tex;
    uint   roughness_tex;
    uint   metallic_tex;
    uint   ao_tex;
    uint   emissive_tex;
    float  alpha_cutoff;
    float  emissive_intensity;
    float  roughness;
    float  metallic;
    float2 pad;
};

#endif

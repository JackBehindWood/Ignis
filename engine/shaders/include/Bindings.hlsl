#ifndef IG_BINDINGS_HLSL
#define IG_BINDINGS_HLSL

// space0 — Bindless material resources (unbounded; Metal argument buffer Tier2)
Texture2D<float4>  g_material_textures[] : register(t0, space0);

// space1 — Per-frame uniforms
#define LIGHT_DIRECTIONAL 0u
#define LIGHT_POINT       1u
#define LIGHT_SPOT        2u
#define LIGHT_RECT        3u

struct LightData
{
    float3 position;
    float  radius;
    float3 color;
    float  intensity;
    float3 direction;
    int    shadow_index;
    float  angle_scale;
    float  angle_offset;
    float  edge_z;
    uint   type;
    float    volumetric;
    float3   spare;
};

struct ShadowView
{
    float4x4 view_projection;
    float4   atlas_rect;
    float4   params;
    float4   range;
};

// debug_mode values — mirror the View menu in EditorActions.cpp
#define DEBUG_MODE_NONE      0u
#define DEBUG_MODE_ALBEDO    1u
#define DEBUG_MODE_NORMALS   2u
#define DEBUG_MODE_ROUGHNESS 3u
#define DEBUG_MODE_METALLIC  4u
#define DEBUG_MODE_OCCLUSION 5u
#define DEBUG_MODE_EMISSIVE  6u
#define DEBUG_MODE_DIRECT_DIFFUSE    7u
#define DEBUG_MODE_DIRECT_SPECULAR   8u
#define DEBUG_MODE_INDIRECT_DIFFUSE  9u
#define DEBUG_MODE_INDIRECT_SPECULAR 10u
#define DEBUG_MODE_CASCADES          11u
#define DEBUG_MODE_LIGHTING_ONLY     12u
#define DEBUG_MODE_LIGHT_COUNT       13u
#define DEBUG_MODE_LIGHT_CLUSTERS    14u
#define DEBUG_MODE_SHADOW            26u
#define DEBUG_MODE_AERIAL            28u
#define DEBUG_MODE_FOG               29u

// What one old, unitless step of light was worth, which display-only views still draw by (Photometry.h).
static const float k_legacy_scale = 10000.0;

#include "Fog.hlsl"

struct FrameUniforms
{
    float4x4         view_projection;
    float3           camera_world_pos;
    float            pre_exposure;
    uint             num_directional_lights;
    uint             num_punctual_lights;
    uint             debug_mode;
    uint             encode_output;
    float            exposure;
    uint             sample_count;
    float2           sky_rotation;
    float4           cascade_ends;
    float3           camera_forward;
    uint             num_cascades;
    float4           cluster_depth_plane;
    float4           cluster_params;
    float4x4         cluster_view_projection;
    float            mip_bias;
    float3           sky_scale;
    float            screen_direct_occlusion;
    float            screen_gi;
    uint             shadow_frame;   // moves the shadow filters' noise; still without accumulation
    uint             shadow_quality; // 0 low, 1 high, 2 ultra
    float            aerial_inverse_range; // one over the metres the air volumes reach; zero without them
    Fog              fog;
};
ConstantBuffer<FrameUniforms> g_frame : register(b0, space1);

// space2 — IBL environment
TextureCube<float4> g_irradiance_cube : register(t0, space2);
TextureCube<float4> g_prefilter_cube  : register(t1, space2);
Texture2D<float2>   g_brdf_lut        : register(t2, space2);
SamplerState        g_ibl_sampler     : register(s0, space2);
SamplerState        g_material_sampler : register(s1, space2);
Texture2D<float4>   g_ltc_matrix      : register(t5, space2);
Texture2D<float4>   g_ltc_amplitude   : register(t6, space2);
// Screen space results, one texel a pixel; 1x1 and zero where there are none.
Texture2D<float4>   g_screen_indirect : register(t11, space2); // bounced light, visibility
Texture2D<float4>   g_screen_bent     : register(t12, space2); // bent normal; alpha 0 means no data
Texture2D<float4>   g_screen_specular : register(t13, space2); // reflected light by how sure, and how sure
Texture2D<float>    g_screen_depth    : register(t14, space2); // view depth of the surface they describe
Texture2D<float2>   g_contact         : register(t15, space2); // sun past what is on screen, its view depth; 1x1: none

// space3 — Per-draw material params (bindless slot references + colour tints)
struct MaterialIndices
{
    float4 albedo_colour;    // base colour tint (linear)
    float4 emissive_colour;  // emissive colour tint (linear)
    uint   albedo_tex;
    uint   normal_tex;
    uint   roughness_tex;
    uint   metallic_tex;
    uint   ao_tex;
    uint   emissive_tex;
    float  alpha_cutoff;
    float  emissive_intensity;
    float  roughness_factor;
    float  metallic_factor;
    float2 _pad;
};
ConstantBuffer<MaterialIndices> g_material : register(b0, space3);

// space8 — Lights: directional first, then punctual
StructuredBuffer<LightData> g_lights : register(t0, space8);

// space9 — Each cluster's light count, then the indices into g_lights (see Lights.hlsl)
StructuredBuffer<uint>      g_light_clusters : register(t0, space9);

// space13 — Shadow views: the cascades first. params: texel size, perspective, how much of the shadow shows
StructuredBuffer<ShadowView> g_shadow_views : register(t0, space13);

// space27 — All-entity instance data (MSL buffer index = descriptor set = 27)
struct GPUInstanceData
{
    float4x4 world_matrix;
    uint     material_index;
    uint3    _pad;
};
StructuredBuffer<GPUInstanceData> g_instances       : register(t0, space27);

// space28 — GPU cull output: visible entity indices (MSL buffer index = descriptor set = 28)
StructuredBuffer<uint>            g_visible_indices  : register(t0, space28);

#endif

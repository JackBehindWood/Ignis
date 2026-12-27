// space0 — Bindless material resources (unbounded; Metal argument buffer Tier2)
Texture2D<float4>  g_material_textures[] : register(t0, space0);

// space1 — Per-frame uniforms
struct DirectionalLight
{
    float3 direction;
    float  intensity;
    float3 color;
    int    shadow_index;
};

struct PointLight
{
    float3 position;
    float  radius;
    float3 color;
    float  intensity;
    int    shadow_index;
    float3 _pad;
};

struct SpotLight
{
    float3 position;
    float  radius;
    float3 color;
    float  intensity;
    float3 direction;
    float  angle_scale;
    float  angle_offset;
    int    shadow_index;
    float2 _pad;
};

struct ShadowView
{
    float4x4 view_projection;
    float4   atlas_rect;
    float4   params;
};

// debug_mode values — mirror the View menu in SceneEditorWorkspace.cpp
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

struct FrameUniforms
{
    float4x4         view_projection;
    float3           camera_world_pos;
    float            _pad0;
    DirectionalLight directional_lights[4];
    PointLight       point_lights[64];
    uint             num_directional_lights;
    uint             num_point_lights;
    uint             debug_mode;
    uint             encode_output;
    SpotLight        spot_lights[32];
    uint             num_spot_lights;
    float            exposure;
    uint             sample_count;
    float            _pad1;
    float4           cascade_ends;
    float3           camera_forward;
    uint             num_cascades;
    ShadowView       shadow_views[36];
};
ConstantBuffer<FrameUniforms> g_frame : register(b0, space1);

// space2 — IBL environment
TextureCube<float4> g_irradiance_cube : register(t0, space2);
TextureCube<float4> g_prefilter_cube  : register(t1, space2);
Texture2D<float2>   g_brdf_lut        : register(t2, space2);
SamplerState        g_ibl_sampler     : register(s0, space2);
SamplerState        g_material_sampler : register(s1, space2);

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

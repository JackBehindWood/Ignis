#pragma once

#include "Ignis/Math/Math.h"
#include "Ignis/Math/Frustum.h"
#include "CameraData.h"
#include "Ignis/Rendering/Resources/RenderMesh.h"
#include "Ignis/Rendering/Materials/PBRMaterialParams.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Pipeline/FrameData.h"
#include "Ignis/Rendering/Pipeline/DevelopSettings.h"
#include "Ignis/Rendering/Pipeline/SceneSettings.h"

namespace Ignis
{

inline constexpr uint32_t k_max_instances = 65536;
inline constexpr uint32_t k_max_batches   = 512;
// Camera and shadow views share one index buffer and one argument buffer.
inline constexpr uint32_t k_max_view_instances    = k_max_instances * 16;
inline constexpr uint32_t k_max_view_batches      = k_max_batches * 8;
inline constexpr float    k_depth_range           = 1000.0f;
inline constexpr uint64_t k_fallback_material_key = 0xFFFF'FFFF'FFFF'FFFEull;

struct DrawIndexedArguments
{
    uint32_t index_count;
    uint32_t instance_count;
    uint32_t first_index;
    int32_t  base_vertex;
    uint32_t base_instance;
};

struct CullProxy // a bounding sphere, as the cull shader reads it
{
    Math::Vec3f world_center;
    float       world_radius;
};

struct GPUInstanceData
{
    Math::Mat4f world_matrix;
    uint32_t    material_index; // into RenderScene::materials
    uint32_t    first_index;    // where its triangles are in the batcher's buffers
    int32_t     base_vertex;
    uint32_t    draw_group; // into RenderScene::draw_groups, k_no_draw_group for what the GPU does not cull
};

struct GPUMotionInstance
{
    Math::Mat4f world;
    Math::Mat4f previous_world;
    uint32_t    material_index;
    uint32_t    padding[3];
};

struct GPUCullConstants
{
    Math::Vec4f planes[6];
    uint32_t    instance_count;
    uint32_t    first_argument;
    uint32_t    _pad[2];
}; // 112 bytes

inline constexpr uint32_t k_no_draw_group = ~0u;

// Opaques drawn with one call: they share mesh, pipelines and winding. A run of RenderScene::caster_proxies.
struct DrawGroup
{
    uint32_t first;
    uint32_t count;
};

// Per-instance drawing proxy: no GRI handles. SceneRenderer resolves mat_key to
// GRI resources via RenderResourceCache and constructs DrawBatch internally.
struct DrawProxy
{
    MeshSlot slot;         // batcher geometry location
    uint32_t entity_index; // index into RenderScene::instance_data[]
    uint16_t buffer_id;    // mesh cache ID (sort key + batch grouping)
    uint16_t material_id;  // material cache ID (sort key + batch grouping)
    uint16_t depth_pso_id; // material_id ^ 0x8000
    bool     is_transparent;
    bool     mirrored;       // the transform flips triangle winding
    uint64_t sort_key_depth; // pre-computed front-to-back key
    uint64_t sort_key_fwd;   // pre-computed state-minimised / back-to-front key
    uint64_t mat_key;        // material asset key → Material* via RenderResourceCache
    // The material's colour and depth pipelines, only compared: draws with the same ones can share a call.
    uintptr_t pipeline_key;
    uintptr_t depth_key;
    bool      masked;
};

// A draw whose transform changed since the last extract.
struct MovedProxy
{
    DrawProxy   proxy;
    Math::Mat4f previous_world;
};

// A sphere the scene's casters covered and one they cover now; a negative radius is none.
struct SceneChange
{
    uint64_t  version;
    CullProxy before;
    CullProxy after;
};

struct RenderScene
{
    Vector<GPUInstanceData> instance_data; // indexed by DrawProxy::entity_index
    Vector<CullProxy>       cull_proxies;  // parallel to instance_data
    Vector<DrawGroup>       draw_groups;
    bool                    gpu_culled = false; // the opaques are not in depth_proxies and fwd_proxies
    // instance_data and cull_proxies are kept between extracts: whose they are, and what changed when.
    uint64_t                  table_id      = 0;
    uint64_t                  table_version = 0;
    Vector<uint64_t>          row_versions; // parallel to instance_data
    uint64_t                  materials_version = 0;
    Vector<SceneChange>       changes;           // oldest first
    uint64_t                  changes_since = 0; // a reader that saw less than this has missed some
    Vector<PBRMaterialParams> materials;         // one row per material in use
    Vector<DrawProxy>         depth_proxies;     // sorted front-to-back, opaques only
    Vector<DrawProxy>         fwd_proxies;       // sorted by fwd_key (opaque state-min, then transparents)
    GPUFrameData              frame_data;
    Vector<GPULightData>      lights;         // directional, then point and spot by importance
    Vector<ShadowSource>      shadow_sources; // parallel to lights
    Math::Frustum             frustum;        // camera frustum for GPU cull pass
    CameraData                camera;
    Vector<DrawProxy>         caster_proxies;   // everything that casts shadows, seen or not
    Vector<GPULightData>      all_local_lights; // every point, spot and rect light, seen or not
    float                     shadow_distance = 60.0f;
    bool                      has_sky         = false;
    SkyCamera                 sky_camera;
    String                    environment_key;                   // the photographed sky, as the scene names it
    Math::Vec3f               sky_radiance = {1.0f, 1.0f, 1.0f}; // of the sky's maps: the sun's under an atmosphere
    Vector<MovedProxy>        moved;                             // visible ones
    uint64_t                  scene_revision = 0;
    DevelopSettings           develop;
    SceneSettings             settings; // of the modules
};

} // namespace Ignis

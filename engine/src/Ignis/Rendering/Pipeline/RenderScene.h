#pragma once

#include "Ignis/Math/Math.h"
#include "Ignis/Math/Frustum.h"
#include "CameraData.h"
#include "Ignis/Rendering/Resources/RenderMesh.h"
#include "Ignis/Rendering/Resources/PBRMaterialParams.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Pipeline/FrameData.h"
#include "Ignis/Rendering/Pipeline/DevelopSettings.h"
#include "Ignis/Rendering/Pipeline/SceneSettings.h"
#include "Ignis/Rendering/Pipeline/ProbeCubes.h"
#include "Ignis/Rendering/Pipeline/ProbeVolumes.h"

namespace Ignis
{

inline constexpr uint32_t k_max_instances = 4096;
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

struct CullProxy
{
    Math::Vec3f world_center;
    float       world_radius;
    uint32_t    entity_index;
};

struct GPUInstanceData
{
    Math::Mat4f world_matrix;
    uint32_t    material_index; // into RenderScene::materials
    uint32_t    first_index;    // where its triangles are in the batcher's buffers
    int32_t     base_vertex;
    uint32_t    padding;
};

struct FrustumPlane
{
    Math::Vec3f normal;
    float       d;
};

struct GPUCullInstance
{
    Math::Vec3f world_center; // 12 bytes
    float       world_radius; //  4 bytes
    uint32_t    entity_index; //  4 bytes
    uint32_t    _pad[3];      // 12 bytes
}; // 32 bytes

struct GPUMotionInstance
{
    Math::Mat4f world;
    Math::Mat4f previous_world;
};

struct GPUCullConstants
{
    FrustumPlane planes[6];      //  96 bytes
    uint32_t     instance_count; //   4 bytes
    uint32_t     _pad[3];        //  12 bytes
}; // 112 bytes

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
};

// A draw whose transform changed since the last extract.
struct MovedProxy
{
    DrawProxy   proxy;
    Math::Mat4f previous_world;
};

struct ReflectionProbe
{
    uint64_t    key; // its entity, from frame to frame
    Math::Vec3f position;
    Math::Quatf rotation;
    Math::Vec3f half_extents;
    float       blend_distance;
    float       intensity;
    int32_t     priority;
    bool        box_projection;
};

struct ProbeVolumeBox
{
    Math::Vec3f position;
    Math::Quatf rotation;
    Math::Vec3f half_extents;
    float       spacing;
};

struct RenderScene
{
    Vector<GPUInstanceData>       instance_data; // indexed by DrawProxy::entity_index
    Vector<CullProxy>             cull_proxies;  // parallel to instance_data
    Vector<PBRMaterialParams>     materials;     // one row per material in use
    Vector<DrawProxy>             depth_proxies; // sorted front-to-back, opaques only
    Vector<DrawProxy>             fwd_proxies;   // sorted by fwd_key (opaque state-min, then transparents)
    GPUFrameData                  frame_data;
    Vector<GPULightData>          lights;         // directional, then point and spot by importance
    Vector<ShadowSource>          shadow_sources; // parallel to lights
    Math::Frustum                 frustum;        // camera frustum for GPU cull pass
    CameraData                    camera;
    Vector<DrawProxy>             caster_proxies; // everything that casts shadows, seen or not
    Vector<ReflectionProbe>       probes;         // highest priority first
    SharedPtr<const ProbeCubes>   probe_cubes;
    Vector<ProbeVolumeBox>        volume_boxes;
    SharedPtr<const ProbeVolumes> probe_volumes;
    Vector<GPULightData>          all_local_lights; // every point, spot and rect light, seen or not
    float                         shadow_distance = 60.0f;
    bool                          has_sky         = false;
    SkyCamera                     sky_camera;
    String                        environment_key;                   // the photographed sky, as the scene names it
    Math::Vec3f                   sky_radiance = {1.0f, 1.0f, 1.0f}; // of the sky's maps: the sun's under an atmosphere
    Vector<MovedProxy>            moved;                             // visible ones
    uint64_t                      scene_revision = 0;
    DevelopSettings               develop;
    SceneSettings                 settings; // of the modules
};

} // namespace Ignis

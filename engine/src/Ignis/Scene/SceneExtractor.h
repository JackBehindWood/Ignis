#pragma once

#include "Scene.h"
#include "Components/Components.h"
#include "Ignis/Asset/AssetColourLut.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/Pipeline/CameraData.h"

namespace Ignis
{

// SceneExtractor owns a per-view RenderScene and reuses its vector capacity across frames.
// The returned reference is valid until the next call to extract().
class AssetMesh;

// Puts a mesh asset into the shared geometry buffers and the resource cache.
void register_scene_mesh(uint64_t key, const AssetMesh& mesh);

class SceneExtractor
{
public:
    // Asset-loading phase: traverse ECS, trigger deferred loads, populate
    // RenderResourceCache with meshes/materials/textures/PSOs, and create
    // engine fallback resources (white texture, fallback material).
    // Safe to call every frame; no-ops on already-cached resources.
    void prepare(Scene& scene);

    // Snapshot phase: cache-hit-only zone — no GPU resource creation.
    // Fills and returns a reference to the internally-owned RenderScene.
    // Valid until the next call to extract() on this instance.
    const RenderScene& extract(const Scene& scene, const CameraData& camera);

private:
    struct RankedLight
    {
        float        score;
        uint32_t     id;
        ShadowSource source;
        GPULightData light;
    };

    // What an entity's instances were built from, and where they are in the table.
    struct ObjectRecord
    {
        entt::entity entity;
        uint64_t     owner;
        uint64_t     mesh_key;
        uint64_t     material_key;
        uint64_t     listed_materials; // hashed
        bool         visible;
        Math::Vec3f  position;
        Math::Quatf  rotation;
        Math::Vec3f  scale;
        uint32_t     first = 0;
        uint32_t     count = 0;
    };

    // What every record depends on.
    struct SceneStamp
    {
        uint64_t scene                               = 0;
        uint64_t resources                           = 0;
        uint32_t pipelines                           = 0;
        uint32_t geometry                            = 0;
        bool     operator==(const SceneStamp&) const = default;
    };

    // Brings the instance table up to date in place; false when it has to be built again.
    bool update_instances(const Scene& scene);
    void build_instances(const Scene& scene, bool same_content);
    void place_instance(uint32_t instance, const Math::Mat4f& world, const Math::Vec3f& scale);
    void refresh_materials();
    void log_change(const CullProxy& before, const CullProxy& after);

    // Appends the point and spot lights the camera can see, most important first.
    // Uploads a scene's lookup table, again once it was edited on disk.
    void prepare_lut(AssetID id);
    void add_punctual_lights(const Scene& scene, const CameraData& camera);

    Vector<RankedLight> m_light_scratch;
    bool                m_warned_lights = false;

    RenderScene       m_scene;       // reused each frame — capacity retained in its vectors
    Vector<DrawProxy> m_vis_scratch; // pre-frustum-cull all-candidate list

    Vector<ObjectRecord>             m_records;
    SceneStamp                       m_stamp;
    Vector<CullProxy>                m_local_bounds; // of each instance, in its own space
    Vector<Math::Mat4f>              m_previous_by_instance;
    Vector<uint32_t>                 m_moved_instances; // of the last extract
    UnorderedMap<uint64_t, uint32_t> m_material_rows;   // material cache key to its row
    Vector<SharedPtr<Material>>      m_row_materials;
    // Inline materials that need no resolving until their component changes.
    UnorderedMap<uint64_t, MaterialComponent> m_settled_materials;
    uint64_t                                  m_settled_revision = 0;
    AssetID                                   m_lut_id{0};
    SharedPtr<AssetColourLut>                 m_lut_asset;
    GRITexture2DPtr                           m_lut;
};

} // namespace Ignis

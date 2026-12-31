#pragma once

#include "Scene.h"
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

    // Appends the point and spot lights the camera can see, most important first.
    // Uploads a scene's lookup table, again once it was edited on disk.
    void prepare_lut(AssetID id);
    void add_punctual_lights(const Scene& scene, const CameraData& camera);

    Vector<RankedLight> m_light_scratch;
    bool                m_warned_lights = false;

    RenderScene       m_scene;       // reused each frame — capacity retained in its vectors
    Vector<DrawProxy> m_vis_scratch; // pre-frustum-cull all-candidate list

    // World matrices by entity and submesh, of the last extract and of this one.
    UnorderedMap<uint64_t, Math::Mat4f> m_previous_worlds;
    UnorderedMap<uint64_t, Math::Mat4f> m_worlds;
    Vector<Math::Mat4f>                 m_previous_by_instance;
    UnorderedMap<uint16_t, uint32_t>    m_material_rows; // material cache id to its row
    uint64_t                            m_revision = 0;
    AssetID                             m_lut_id{0};
    SharedPtr<AssetColourLut>           m_lut_asset;
    GRITexture2DPtr                     m_lut;
};

} // namespace Ignis

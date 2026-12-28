#pragma once

#include "Scene.h"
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
        GPULightData light;
    };

    // Appends the point and spot lights the camera can see, most important first.
    void add_punctual_lights(const Scene& scene, const CameraData& camera);

    Vector<RankedLight> m_light_scratch;
    bool                m_warned_lights = false;

    RenderScene       m_scene;       // reused each frame — capacity retained in its vectors
    Vector<DrawProxy> m_vis_scratch; // pre-frustum-cull all-candidate list
};

} // namespace Ignis

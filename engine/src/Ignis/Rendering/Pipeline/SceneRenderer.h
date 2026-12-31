#pragma once

#include "Ignis/Rendering/RayTracing/RayViewPass.h"
#include "Ignis/Rendering/Pipeline/ForwardPipeline.h"
#include "Ignis/Rendering/Pipeline/DeferredPipeline.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"

namespace Ignis
{
class RGBuilder;

struct SceneRenderHandles
{
    RGTextureHandle color;
    RGTextureHandle depth;
    DrawHandles     draws{};
    RGBufferHandle  gpu_visible{};
};

// Orchestrates a view: the work every pipeline shares, the pipeline that draws it, then post. Holds no view state.
class SceneRenderer
{
public:
    SceneRenderHandles render_scene(SceneView&, const RenderScene&, RGBuilder&);
    // Resolves, develops and encodes the scene; returns the display image and the single-sample depth for overlays.
    SceneRenderHandles render_post(SceneView&, const SceneRenderHandles& scene, RGBuilder&);
    // A still depth for overlays when the frame accumulates, whose own depth moves with the jitter. Invalid
    // otherwise: the depth render_post returns then serves.
    RGTextureHandle render_overlay_depth(SceneView&, const SceneRenderHandles& scene, RGBuilder&);

private:
    ForwardPipeline  m_forward;
    DeferredPipeline m_deferred;
    RayViewPass      m_ray_view;
};

} // namespace Ignis

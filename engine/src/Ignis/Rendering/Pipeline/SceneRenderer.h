#pragma once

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
};

// Orchestrates a view: the work every pipeline shares, the pipeline that draws it, then post. Holds no view state.
class SceneRenderer
{
public:
    SceneRenderHandles render_scene(SceneView&, const RenderScene&, RGBuilder&);
    // Resolves and develops the scene; returns the display image and the single-sample depth for overlays.
    SceneRenderHandles render_tonemap(SceneView&, const SceneRenderHandles& scene, RGBuilder&);

private:
    ForwardPipeline  m_forward;
    DeferredPipeline m_deferred;
};

} // namespace Ignis

#pragma once

#include "Ignis/Rendering/Pipeline/PipelineInputs.h"

namespace Ignis
{
class RGBuilder;

// Deferred: G-buffer, one lighting pass over the light clusters, then what the G-buffer cannot
// hold (materials without a G-buffer shader, the sky, blended materials) drawn forward.
class DeferredPipeline
{
public:
    // Fills depth, and what the rest of the frame reads about the surfaces.
    GeometryHandles add_geometry(SceneView& view, RGBuilder& builder, const PipelineInputs& inputs);
    void add_lighting(SceneView& view, const RenderScene& rs, RGBuilder& builder, const PipelineInputs& inputs,
                      const GeometryHandles& geometry);
};

} // namespace Ignis

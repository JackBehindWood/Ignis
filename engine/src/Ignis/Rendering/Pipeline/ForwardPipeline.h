#pragma once

#include "Ignis/Rendering/Pipeline/PipelineInputs.h"

namespace Ignis
{
class RGBuilder;

// Forward+: depth pre-pass, then sky and lit geometry over the light clusters.
class ForwardPipeline
{
public:
    // Fills depth, and what the rest of the frame reads about the surfaces.
    GeometryHandles add_geometry(SceneView& view, RGBuilder& builder, const PipelineInputs& inputs);
    void add_lighting(SceneView& view, const RenderScene& rs, RGBuilder& builder, const PipelineInputs& inputs,
                      const GeometryHandles& geometry);
};

} // namespace Ignis

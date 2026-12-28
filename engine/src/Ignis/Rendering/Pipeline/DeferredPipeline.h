#pragma once

#include "Ignis/Rendering/Pipeline/PipelineInputs.h"

namespace Ignis
{
class RGBuilder;

// Deferred: depth pre-pass, G-buffer, one lighting pass over the light clusters, then what the G-buffer cannot
// hold (materials without a G-buffer shader, the sky, blended materials) drawn forward.
class DeferredPipeline
{
public:
    void add_passes(SceneView& view, const RenderScene& rs, RGBuilder& builder, const PipelineInputs& inputs);
};

} // namespace Ignis

#pragma once

#include "Ignis/Rendering/Pipeline/PipelineInputs.h"

namespace Ignis
{
class RGBuilder;

// Forward+: depth pre-pass, then sky and lit geometry over the light clusters.
class ForwardPipeline
{
public:
    void add_passes(SceneView& view, const RenderScene& rs, RGBuilder& builder, const PipelineInputs& inputs);
};

} // namespace Ignis

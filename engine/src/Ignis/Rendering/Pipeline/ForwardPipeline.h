#pragma once

#include "Ignis/Rendering/Passes/ShadowPass.h"

namespace Ignis
{
class RGBuilder;

// What the shared passes have recorded before a pipeline draws the view.
struct PipelineInputs
{
    RGTextureHandle   color;
    RGTextureHandle   depth;
    DrawHandles       draws;
    RGBufferHandle    gpu_visible;
    ShadowAtlases     shadows;
    AtmosphereHandles atmosphere; // when the scene has one
    RGBufferHandle    clusters;   // the light lists, when the view uses them
};

// The forward pass order: depth pre-pass, then sky and lit geometry.
class ForwardPipeline
{
public:
    void add_passes(SceneView& view, const RenderScene& rs, RGBuilder& builder, const PipelineInputs& inputs);
};

} // namespace Ignis

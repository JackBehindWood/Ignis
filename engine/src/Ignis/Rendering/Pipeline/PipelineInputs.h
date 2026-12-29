#pragma once

#include "Ignis/Rendering/Passes/GBufferPass.h"
#include "Ignis/Rendering/Passes/LitPass.h"

namespace Ignis
{

// What the shared passes have recorded before a pipeline draws the view.
struct PipelineInputs
{
    RGTextureHandle color;
    RGTextureHandle depth;
    DrawHandles     draws;
    RGBufferHandle  gpu_visible;
    LightingHandles lighting;
};

// What a pipeline's geometry passes leave for the stages between them and its lighting.
struct GeometryHandles
{
    RGTextureHandle normal;  // normal and roughness at the scene's samples; only for screen space effects
    GBufferHandles  gbuffer; // deferred
};

} // namespace Ignis

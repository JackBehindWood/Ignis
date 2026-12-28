#pragma once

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

} // namespace Ignis

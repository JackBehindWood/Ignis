#pragma once

#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGResource.h"

namespace Ignis
{

class RGBuilder;

// Picks this frame's exposure before the view is drawn: the settings', or for an adapting view the one the GPU
// reached a few frames ago.
void prepare_exposure(SceneView& view);
// Meters the scene's image and moves the view's exposure towards it; returns the buffer Develop reads.
RGBufferHandle add_exposure_passes(SceneView& view, RGBuilder& builder, RGTextureHandle color);

} // namespace Ignis

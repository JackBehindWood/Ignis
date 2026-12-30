#pragma once

#include "Ignis/Rendering/Passes/LitPass.h"

namespace Ignis
{

// Lights the fog in froxels over the view and sums them along each ray. Needs the view's fog constants.
RGTextureHandle add_fog_passes(SceneView& view, const RenderScene& rs, RGBuilder& builder,
                               const LightingHandles& lighting);

} // namespace Ignis

#pragma once

#include "Ignis/Rendering/ScreenSpace/ScreenInputs.h"

namespace Ignis
{
class RGBuilder;
struct RenderScene;
struct DenoiserHistory;

// Traced at half resolution: the open direction and visibility, and the light bounced onto the surface.
struct DenoisedSignals
{
    RGTextureHandle open;
    RGTextureHandle bounce;
};

// Filters signals traced from the full pixel `offset` of each block, over frames and space. Gives them filtered at the
// same size, which is also next frame's history.
DenoisedSignals add_denoise_passes(SceneView& view, const RenderScene& rs, RGBuilder& builder,
                                   const DenoisedSignals& traced, const ScreenInputs& inputs, RGTextureHandle velocity,
                                   DenoiserHistory& history, const uint32_t (&offset)[2]);

} // namespace Ignis

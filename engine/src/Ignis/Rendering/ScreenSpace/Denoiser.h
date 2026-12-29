#pragma once

#include "Ignis/Rendering/ScreenSpace/ScreenInputs.h"

namespace Ignis
{
class RGBuilder;
struct RenderScene;
struct DenoiserHistory;

// Filters `signal`, traced at half resolution from the full pixel `offset` of each block, over frames and space. Gives
// the filtered signal at the same size, which is also next frame's history.
RGTextureHandle add_denoise_passes(SceneView& view, const RenderScene& rs, RGBuilder& builder, RGTextureHandle signal,
                                   const ScreenInputs& inputs, RGTextureHandle velocity, DenoiserHistory& history,
                                   const uint32_t (&offset)[2]);

} // namespace Ignis

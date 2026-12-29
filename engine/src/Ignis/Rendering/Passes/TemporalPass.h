#pragma once

#include "Ignis/Rendering/Passes/MotionPass.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"

namespace Ignis
{
class RGBuilder;

// A multisampled scene's colour as one sample per pixel.
RGTextureHandle add_colour_resolve(SceneView& view, float exposure, RGBuilder& builder, RGTextureHandle color);

// Accumulates the view's frames. Returns what to show: the new history, or the debug view's picture of it.
RGTextureHandle add_temporal_pass(SceneView& view, const RenderScene& rs, RGBuilder& builder, RGTextureHandle color,
                                  RGTextureHandle depth, const MotionHandles& motion,
                                  const RGHistoryTextureHandles& history);

} // namespace Ignis

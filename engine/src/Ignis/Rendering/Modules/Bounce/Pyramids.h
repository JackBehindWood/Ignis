#pragma once

#include "Ignis/Rendering/Modules/Bounce/BounceViewState.h"
#include "Ignis/Rendering/Passes/PassCommon.h"
#include "Ignis/Rendering/Resources/ScreenPipelines.h"

namespace Ignis
{
class RGBuilder;

uint32_t pyramid_levels(uint32_t width, uint32_t height);

// The closest depth under each texel, level by level.
RGTextureHandle add_depth_pyramid(SceneView& view, BounceViewState& bounce, RGBuilder& builder,
                                  const PyramidPipelines& pipelines, RGTextureHandle depth);
// `lit`, brought to this frame's pre-exposure by `scale`, and its means level by level.
RGTextureHandle add_colour_pyramid(SceneView& view, BounceViewState& bounce, RGBuilder& builder,
                                   const PyramidPipelines& pipelines, RGTextureHandle lit, float scale);
// Keeps a lit frame for the next one, for views that accumulate none.
void add_colour_history(SceneView& view, RGBuilder& builder, const PyramidPipelines& pipelines, RGTextureHandle lit,
                        RGTextureHandle history);

} // namespace Ignis

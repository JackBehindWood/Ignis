#pragma once

#include "Ignis/Rendering/Modules/Bounce/BounceViewState.h"
#include "Ignis/Rendering/Modules/Bounce/ScreenGrid.h"

namespace Ignis
{
struct BouncePipelines;
class RGBuilder;

// The view's screen debug mode, drawn from what the effects left in `screen`: display colours.
RGTextureHandle add_screen_debug_pass(SceneView& view, BounceViewState& bounce, RGBuilder& builder,
                                      const BouncePipelines& owned, const ScreenInputs& inputs,
                                      const ScreenLightingHandles& screen);

} // namespace Ignis

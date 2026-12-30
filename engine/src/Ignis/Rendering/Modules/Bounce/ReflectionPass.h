#pragma once

#include "Ignis/Rendering/Modules/Bounce/BounceViewState.h"
#include "Ignis/Rendering/Modules/Bounce/ScreenGrid.h"

namespace Ignis
{
struct BouncePipelines;
class RGBuilder;
struct LightingHandles;
struct RenderScene;

// What the frame before shows along each surface's reflection. Fills the specular and view depth of `screen`.
void add_reflection_pass(SceneView& view, BounceViewState& bounce, const RenderScene& rs, RGBuilder& builder,
                         const BouncePipelines& owned, const ScreenInputs& inputs, RGTextureHandle velocity,
                         RGTextureHandle depth_pyramid, RGTextureHandle colour, ScreenLightingHandles& screen,
                         const LightingHandles& lighting);

} // namespace Ignis

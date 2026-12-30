#pragma once

#include "Ignis/Rendering/Modules/Bounce/BounceViewState.h"
#include "Ignis/Rendering/Modules/Bounce/ScreenGrid.h"

namespace Ignis
{
struct BouncePipelines;
class RGBuilder;
struct LightingHandles;
struct RenderScene;

// How open each surface is to the light around it, for the lit passes to read.
ScreenLightingHandles add_ambient_pass(SceneView& view, BounceViewState& bounce, const RenderScene& rs,
                                       RGBuilder& builder, const BouncePipelines& owned, const ScreenInputs& inputs,
                                       RGTextureHandle velocity, RGTextureHandle colour,
                                       const LightingHandles& lighting);

} // namespace Ignis

#pragma once

#include "Ignis/Rendering/ScreenSpace/ScreenInputs.h"

namespace Ignis
{
class RGBuilder;
struct RenderScene;

// How open each surface is to the light around it, for the lit passes to read.
ScreenLightingHandles add_ambient_pass(SceneView& view, const RenderScene& rs, RGBuilder& builder,
                                       const ScreenInputs& inputs, RGTextureHandle velocity, RGTextureHandle colour);

} // namespace Ignis

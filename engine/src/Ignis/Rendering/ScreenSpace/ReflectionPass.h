#pragma once

#include "Ignis/Rendering/ScreenSpace/ScreenInputs.h"

namespace Ignis
{
class RGBuilder;
struct LightingHandles;
struct RenderScene;

// What the frame before shows along each surface's reflection. Fills the specular and view depth of `screen`.
void add_reflection_pass(SceneView& view, const RenderScene& rs, RGBuilder& builder, const ScreenInputs& inputs,
                         RGTextureHandle velocity, RGTextureHandle depth_pyramid, RGTextureHandle colour,
                         ScreenLightingHandles& screen, const LightingHandles& lighting);

} // namespace Ignis

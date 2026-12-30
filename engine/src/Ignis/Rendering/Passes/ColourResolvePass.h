#pragma once

#include "Ignis/Rendering/RenderGraph/RGResources.h"

namespace Ignis
{

class RGBuilder;
class SceneView;

// A multisampled scene's colour as one sample per pixel.
RGTextureHandle add_colour_resolve(SceneView& view, float exposure, RGBuilder& builder, RGTextureHandle color);

} // namespace Ignis

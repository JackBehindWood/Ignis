#pragma once

#include "Ignis/Rendering/RenderGraph/RGResource.h"

namespace Ignis
{

class RGBuilder;
class SceneView;
struct RenderScene;

// How much of the sun gets past what is on screen near each pixel, at half size, with the view depth it was found at.
// `depth` is single sampled.
RGTextureHandle add_contact_shadow_pass(SceneView& view, const RenderScene& rs, RGBuilder& builder,
                                        RGTextureHandle depth);

} // namespace Ignis

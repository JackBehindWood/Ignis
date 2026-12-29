#pragma once

#include "Ignis/Rendering/Passes/PassCommon.h"

namespace Ignis
{
class RGBuilder;

// The surfaces screen space effects read, one sample per pixel.
struct ScreenInputs
{
    RGTextureHandle depth;
    RGTextureHandle normal; // as the G-buffer packs GB1
};

// Takes the scene's depth and normals; a multisampled scene's are reduced to each pixel's closest sample.
ScreenInputs add_screen_inputs(SceneView& view, RGBuilder& builder, RGTextureHandle depth, RGTextureHandle normal);

} // namespace Ignis

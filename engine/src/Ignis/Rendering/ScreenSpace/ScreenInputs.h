#pragma once

#include "Ignis/Rendering/ScreenSpace/ScreenEffectSettings.h"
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

// The pixels the effects trace from: one of every `scale` square, another each frame.
struct ScreenGrid
{
    uint32_t scale;
    uint32_t size[2]; // traced pixels
    uint32_t offset[2];
};

ScreenGrid screen_grid(SceneView& view, uint32_t scale);

// The view's quality setting as sample counts, with what a test asks for in its place.
ScreenSampling screen_sampling(const SceneView& view);

} // namespace Ignis

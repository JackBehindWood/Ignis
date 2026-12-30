#pragma once

#include "Ignis/Rendering/Modules/Bounce/ScreenEffectSettings.h"
#include "Ignis/Rendering/Passes/ScreenInputs.h"

namespace Ignis
{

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

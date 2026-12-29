#pragma once

#include "Ignis/Rendering/Passes/PassCommon.h"

namespace Ignis
{
class RGBuilder;

struct ShadowAtlases
{
    RGTextureHandle cascades;
    RGTextureHandle local;
};

// One pass per atlas with a tile to redraw; the handles name the atlases any view is in.
ShadowAtlases add_shadow_passes(SceneView& view, RGBuilder& builder, const DrawHandles& draws);

} // namespace Ignis

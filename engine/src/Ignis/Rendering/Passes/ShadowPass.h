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

// One pass per atlas that has a shadow view in it.
ShadowAtlases add_shadow_passes(SceneView& view, RGBuilder& builder, const DrawHandles& draws);

} // namespace Ignis

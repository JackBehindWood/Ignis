#pragma once

#include "Ignis/Rendering/RenderGraph/RGBindingSet.h"
#include "Ignis/Rendering/Passes/PassCommon.h"

namespace Ignis
{
class RGBuilder;

struct GBufferHandles
{
    RGTextureHandle albedo_metallic;
    RGTextureHandle normal_roughness;
    RGTextureHandle occlusion;
};

// Draws the opaque and masked materials that have a G-buffer shader, with their depth. Emissive, and the material
// debug views, go to colour. Colour and depth are cleared here.
GBufferHandles add_gbuffer_pass(SceneView& view, RGBuilder& builder, RGTextureHandle color, RGTextureHandle depth,
                                const DrawHandles& draws, const RGBindingSet& media, RGTextureHandle fog);

} // namespace Ignis

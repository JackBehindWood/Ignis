#pragma once

#include "Ignis/Rendering/Passes/ShadowPass.h"

namespace Ignis
{
struct ComputePipelineEntry;

// Both atlases side by side, local then cascades, with their tiles outlined: orange where drawn this frame, green
// where kept from an earlier one, and darker the less of its shadow shows.
RGTextureHandle add_shadow_atlas_debug_pass(SceneView& view, RGBuilder& builder, const ComputePipelineEntry& pipeline,
                                            const ShadowAtlases& atlases);

} // namespace Ignis

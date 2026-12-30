#pragma once

#include "Ignis/Rendering/Passes/MotionPass.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"

namespace Ignis
{
class Material;
class RGBuilder;

// One for the accumulation, and one for each debug view of it.
using TemporalMaterials = Array<SharedPtr<Material>, 3>;

// Accumulates the view's frames. Returns what to show: the new history, or the debug view's picture of it.
RGTextureHandle add_temporal_pass(SceneView& view, const RenderScene& rs, RGBuilder& builder, RGTextureHandle color,
                                  RGTextureHandle depth, const MotionHandles& motion,
                                  const RGHistoryTextureHandles& history, const TemporalMaterials& materials);

} // namespace Ignis

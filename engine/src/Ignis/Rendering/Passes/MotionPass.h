#pragma once

#include "Ignis/Rendering/Passes/PassCommon.h"
#include "Ignis/Rendering/Core/PipelineEntry.h"

namespace Ignis
{
class RGBuilder;
class Material;

struct MotionHandles
{
    RGTextureHandle velocity;
    RGTextureHandle reactive;
};

// What the motion pass draws a material with; null when its shader has not compiled.
const PipelineEntry* motion_pipeline(const Material& material);

// The one sample depth a multisampled scene's passes after geometry read: the closest sample.
RGTextureHandle add_depth_resolve(SceneView& view, RGBuilder& builder, RGTextureHandle depth);
// The farthest sample of each pixel into `flat`, as the tonemap resolves depth for overlays.
void add_farthest_depth_resolve(RGBuilder& builder, RGTextureHandle depth, RGTextureHandle flat);

// Writes the motion of the view's moved draws and the reactivity of its blended ones. Camera motion is left to the
// reader, which gets it from depth.
MotionHandles add_motion_pass(SceneView& view, RGBuilder& builder, RGTextureHandle depth);

} // namespace Ignis

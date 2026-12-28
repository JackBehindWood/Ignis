#pragma once

#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGResource.h"

namespace Ignis
{
class RGBuilder;

// Develops a single sampled scene image into `target`, sharpening it on the way when the frame accumulated.
void add_post_passes(SceneView& view, const PostSettings& settings, RGBuilder& builder, RGTextureHandle color,
                     RGTextureHandle target);

} // namespace Ignis

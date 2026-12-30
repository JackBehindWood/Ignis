#pragma once

#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGBindingSet.h"

namespace Ignis
{
class RGBuilder;

// Develops a single sampled scene image into `target`, sharpening it on the way when the frame accumulated.
// `published` binds over the neutral images of the develop shader.
void add_post_passes(SceneView& view, const PostSettings& settings, RGBuilder& builder, RGTextureHandle color,
                     RGBufferHandle exposure, const RGBindingSet& published, RGTextureHandle target);

} // namespace Ignis

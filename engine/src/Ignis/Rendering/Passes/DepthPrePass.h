#pragma once

#include "Ignis/Rendering/Passes/PassCommon.h"

namespace Ignis
{
class RGBuilder;

// Clears the depth target and fills it with the opaque geometry, seen through `frame`. gpu_visible is read when valid.
void add_depth_prepass(SceneView& view, RGBuilder& builder, RGTextureHandle depth, const DrawHandles& draws,
                       RGBufferHandle gpu_visible, const FrameUniformAllocator::Allocation& frame);

} // namespace Ignis

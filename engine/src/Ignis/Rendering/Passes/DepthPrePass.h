#pragma once

#include "Ignis/Rendering/Passes/PassCommon.h"

namespace Ignis
{
class RGBuilder;

// Clears the depth target and fills it with the opaque geometry, seen through `frame`. gpu_visible is read when valid.
void add_depth_prepass(SceneView& view, RGBuilder& builder, RGTextureHandle depth, const DrawHandles& draws,
                       RGBufferHandle gpu_visible, const FrameUniformAllocator::Allocation& frame);

// The pre-pass for screen space effects: also writes each surface's normal and roughness. Clears both targets and draws
// the materials that have a pre-pass shader.
void add_surface_prepass(SceneView& view, RGBuilder& builder, RGTextureHandle depth, RGTextureHandle normal,
                         const DrawHandles& draws, RGBufferHandle gpu_visible);

// Adds the depth of the opaque draws an earlier pass left out: those `drawn` says it did not draw.
void add_depth_fill(SceneView& view, RGBuilder& builder, RGTextureHandle depth, const DrawHandles& draws,
                    bool (*drawn)(const Material&));

} // namespace Ignis

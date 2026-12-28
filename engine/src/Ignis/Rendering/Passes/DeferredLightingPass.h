#pragma once

#include "Ignis/Rendering/Passes/GBufferPass.h"
#include "Ignis/Rendering/Passes/LitPass.h"

namespace Ignis
{

// Takes a pixel and its depth to a position relative to the camera.
Math::Mat4f inverse_view_projection_at_camera(const CameraData& camera, const Math::Vec2f& jitter);

// Shades every pixel the G-buffer pass covered and adds it to colour.
void add_deferred_lighting_pass(SceneView& view, const RenderScene& rs, RGBuilder& builder, RGTextureHandle color,
                                RGTextureHandle depth, const GBufferHandles& gbuffer, const LightingHandles& lighting);

} // namespace Ignis

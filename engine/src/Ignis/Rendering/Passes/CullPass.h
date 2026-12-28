#pragma once

#include "Ignis/Rendering/Passes/PassCommon.h"

namespace Ignis
{
class RGBuilder;

// GPU frustum culling. Returns the buffer of visible indices, invalid when nothing was recorded.
RGBufferHandle add_cull_pass(SceneView& view, RGBuilder& builder, uint32_t entity_count);

} // namespace Ignis

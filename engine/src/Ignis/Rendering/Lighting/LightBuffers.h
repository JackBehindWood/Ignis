#pragma once

#include "Ignis/Foundation/Vector.h"
#include "Ignis/Rendering/Core/FrameUniformAllocator.h"
#include "Ignis/Rendering/Lighting/LightData.h"

namespace Ignis
{
class ShaderBinder;

// The lights of one frame, directional ones first.
FrameUniformAllocator::Allocation upload_lights(FrameUniformAllocator& allocator, const Vector<GPULightData>& lights);
void                              bind_lights(ShaderBinder& binder, const FrameUniformAllocator::Allocation& lights);

} // namespace Ignis

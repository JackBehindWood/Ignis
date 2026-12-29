#pragma once

#include "Ignis/Foundation/Vector.h"
#include "Ignis/Rendering/Core/FrameUniformAllocator.h"
#include "Ignis/Rendering/Lighting/LightData.h"

namespace Ignis
{
class ShaderBinder;
class GRIBuffer;

// The lights of one frame, directional ones first.
FrameUniformAllocator::Allocation upload_lights(FrameUniformAllocator& allocator, const Vector<GPULightData>& lights);
// Without cluster lists or shadow views the shader reads none, and the lights stand in to fill the bindings.
void bind_lights(ShaderBinder& binder, const FrameUniformAllocator::Allocation& lights, GRIBuffer* clusters = nullptr,
                 const FrameUniformAllocator::Allocation* shadow_views = nullptr);

} // namespace Ignis

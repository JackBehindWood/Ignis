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
// Without cluster lists the shader reads none, and the lights stand in for them to fill the binding.
void bind_lights(ShaderBinder& binder, const FrameUniformAllocator::Allocation& lights, GRIBuffer* clusters = nullptr);

} // namespace Ignis

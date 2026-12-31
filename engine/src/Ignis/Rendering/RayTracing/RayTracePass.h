#pragma once

#include "Ignis/Rendering/GRI/GRIRayTracing.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

// `count` GRIRays from `rays` against the scene, a GRIRayHit each into `hits`.
void add_ray_trace_pass(RGBuilder& builder, const char* name, GRIAccelerationStructure* scene, RGBufferHandle rays,
                        RGBufferHandle hits, uint32_t count);

} // namespace Ignis

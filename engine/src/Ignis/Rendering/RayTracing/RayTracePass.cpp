#include "igpch.h"
#include "RayTracePass.h"
#include "Ignis/Rendering/GRI/GRICommandList.h"

namespace Ignis
{

void add_ray_trace_pass(RGBuilder& builder, const char* name, GRIAccelerationStructure* scene, RGBufferHandle rays,
                        RGBufferHandle hits, uint32_t count)
{
    builder.read_storage_buffer(rays);
    builder.write_storage_buffer(hits);
    builder.add_compute_pass(name, [scene, rays, hits, count](const RGResources& resources, GRICommandList& cmd)
                             { cmd.trace_rays(scene, resources.get(rays), resources.get(hits), count); });
}

} // namespace Ignis

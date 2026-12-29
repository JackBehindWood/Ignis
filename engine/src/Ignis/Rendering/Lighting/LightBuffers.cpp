#include "igpch.h"
#include "LightBuffers.h"

#include "Ignis/Rendering/Core/ShaderBinder.h"

namespace Ignis
{

FrameUniformAllocator::Allocation upload_lights(FrameUniformAllocator& allocator, const Vector<GPULightData>& lights)
{
    // The pipeline requires the buffer even when there is no light to read from it.
    static const GPULightData k_none{};
    if (lights.empty())
    {
        return allocator.allocate(&k_none, sizeof(k_none));
    }
    return allocator.allocate(lights.data(), static_cast<uint32_t>(lights.size() * sizeof(GPULightData)));
}

void bind_lights(ShaderBinder& binder, const FrameUniformAllocator::Allocation& lights, GRIBuffer* clusters,
                 const FrameUniformAllocator::Allocation* shadow_views)
{
    const FrameUniformAllocator::Allocation& views = shadow_views ? *shadow_views : lights;
    binder.storage_buffer("g_shadow_views", views.buffer, views.offset);
    binder.storage_buffer("g_lights", lights.buffer, lights.offset);
    if (clusters)
    {
        binder.storage_buffer("g_light_clusters", clusters);
    }
    else
    {
        binder.storage_buffer("g_light_clusters", lights.buffer, lights.offset);
    }
}

} // namespace Ignis

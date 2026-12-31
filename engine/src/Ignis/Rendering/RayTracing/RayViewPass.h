#pragma once

#include "Ignis/Math/Math.h"
#include "Ignis/Rendering/Core/PipelineEntry.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

class SceneView;
struct RenderScene;

// A ray through each pixel of a view and what it hit.
struct PrimaryRays
{
    struct Params // as raytracing/ray_view.hlsl
    {
        Math::Mat4f inverse_view_projection;
        Math::Vec3f camera;
        uint32_t    width, height, pad[3];
    } params{};
    RGBufferHandle rays, hits;
};

// Shows what rays see, to hold against the rasterised picture.
class RayViewPass
{
public:
    static constexpr uint32_t k_debug_mode = 31;

    // False where nothing can be traced.
    bool add_primary_rays(SceneView& view, const RenderScene& rs, RGBuilder& builder, PrimaryRays& out);
    // The picture, or an invalid handle where nothing can be traced.
    RGTextureHandle add(SceneView& view, const RenderScene& rs, RGBuilder& builder);

private:
    SharedPtr<ComputePipelineEntry> m_rays;
    SharedPtr<ComputePipelineEntry> m_show;
};

} // namespace Ignis

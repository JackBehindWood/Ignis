#include "igpch.h"
#include "LuxModule.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGBlackboard.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

namespace
{

// As WorldLight.hlsl.
struct ProbeData
{
    Math::Vec4f position_intensity;
    Math::Vec4f rotation;
    Math::Vec4f half_blend;
    uint32_t    cube, box_projection, padding[2];
};

struct ProbeSet
{
    uint32_t  count[4] = {};
    ProbeData probes[k_max_reflection_probes];
};

ProbeSet probe_set(const RenderScene& rs)
{
    ProbeSet set;
    for (const ReflectionProbe& probe : rs.probes)
    {
        const auto cube = rs.probe_cubes->index.find(probe.key);
        // One added since the last bake has nothing to show yet.
        if (cube == rs.probe_cubes->index.end() || set.count[0] == k_max_reflection_probes)
        {
            continue;
        }
        const Math::Vec3f& p       = probe.position;
        const Math::Quatf& q       = probe.rotation;
        const Math::Vec3f& h       = probe.half_extents;
        set.probes[set.count[0]++] = {{p.x, p.y, p.z, probe.intensity},      {q.x, q.y, q.z, q.w},
                                      {h.x, h.y, h.z, probe.blend_distance}, cube->second,
                                      probe.box_projection ? 1u : 0u,        {}};
    }
    return set;
}

} // namespace

void LuxModule::create_pipelines(PipelineContext&)
{
    if (m_no_probes)
    {
        return;
    }
    const Vector<uint8_t> black(8, 0); // one RGBA16Float texel
    GRITexture2DDesc      desc;
    desc.width = desc.height    = 1;
    desc.array_layers           = 2; // one layer would be a cube, not an array of them
    desc.format                 = GRIPixelFormat::RGBA16Float;
    desc.allow_unordered_access = true;
    m_no_probes                 = RenderSystem::get_gri()->create_cubemap(desc);
    for (uint32_t slice = 0; slice < 12; ++slice)
    {
        RenderSystem::get_gri()->update_texture(m_no_probes.get(), slice, 0, black.data(), black.size());
    }
}

void LuxModule::record(RecordPoint point, RecordContext& context)
{
    const RenderScene& rs = context.scene;
    // Captures do not reflect probes: theirs would be the last bake's.
    if (point != RecordPoint::AfterGeometry || !context.view.sky_behind || !rs.probe_cubes)
    {
        return;
    }
    RGBindingSet&                           published = context.blackboard.add<Published<WorldLightRole>>().bindings;
    const auto                              set       = probe_set(rs);
    const FrameUniformAllocator::Allocation block     = Renderer::get_frame_allocator().allocate(&set, sizeof(set));
    published.add("g_probes", block.buffer, block.offset);
    published.add("g_probe_cubes", context.builder.import_texture("probe_cubes", rs.probe_cubes->cubes.get()));
}

void LuxModule::bind_neutral(ShaderBinder& binder) const
{
    const ProbeSet none{};
    bind_uniform(binder, "g_probes", &none, sizeof(none));
    binder.texture("g_probe_cubes", m_no_probes.get());
}

} // namespace Ignis

#include "igpch.h"
#include "LuxModule.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Passes/DeferredLightingPass.h"
#include "Ignis/Rendering/Passes/ScreenInputs.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGBlackboard.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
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
    uint32_t       count[4] = {}; // probes, volumes
    ProbeData      probes[k_max_reflection_probes];
    GPUProbeVolume volumes[k_max_probe_volumes];
};

namespace
{

// As probe_view.hlsl.
struct VolumeList
{
    uint32_t       count[4] = {};
    GPUProbeVolume volumes[k_max_probe_volumes];
};

// As gather.hlsl.
struct GatherParams
{
    Math::Mat4f    inverse_view_projection;
    Math::Vec3f    camera;
    float          pre_exposure;
    uint32_t       size[2], half_size[2];
    uint32_t       count[4];
    GPUProbeVolume volumes[k_max_probe_volumes];
};

ProbeSet probe_set(const RenderScene& rs)
{
    ProbeSet set;
    if (rs.probe_volumes)
    {
        set.count[1] = static_cast<uint32_t>(rs.probe_volumes->volumes.size());
        std::copy(rs.probe_volumes->volumes.begin(), rs.probe_volumes->volumes.end(), set.volumes);
    }
    for (const ReflectionProbe& probe : rs.probes)
    {
        if (!rs.probe_cubes)
        {
            break;
        }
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

void LuxModule::configure(ViewRequest& request)
{
    const uint32_t shown = request.view.scene_debug_mode();
    if (request.scene.probe_volumes && request.view.sky_behind && request.view.screen_effects &&
        (shown == 0 || shown >= 9))
    {
        request.needs.surfaces = true;
    }
}

void LuxModule::create_pipelines(PipelineContext& context)
{
    GRIBufferDesc empty;
    empty.size    = 16;
    empty.usage   = GRIBufferUsage::StorageBuffer;
    m_no_volumes  = RenderSystem::get_gri()->create_buffer(empty);
    m_rays        = context.compute("modules/lux/ray_view.hlsl", "CSRays");
    m_show        = context.compute("modules/lux/ray_view.hlsl", "CSShow");
    m_show_probes = context.compute("modules/lux/probe_view.hlsl", "CSShow");
    m_gather      = context.compute("modules/lux/gather.hlsl");
    if (!m_no_gather)
    {
        const Vector<uint8_t> none(8, 0); // one RGBA16Float texel
        GRITexture2DDesc      texel;
        texel.width = texel.height = 1;
        texel.format               = GRIPixelFormat::RGBA16Float;
        texel.initial_data         = none.data();
        texel.initial_data_size    = static_cast<uint32_t>(none.size());
        m_no_gather                = RenderSystem::get_gri()->create_texture2d(texel);
    }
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
    if (point == RecordPoint::Debug &&
        (context.view.debug_mode == k_ray_view || context.view.debug_mode == k_volume_view))
    {
        record_ray_view(context);
        return;
    }
    const RenderScene& rs = context.scene;
    if (point != RecordPoint::AfterGeometry || (!rs.probe_cubes && !rs.probe_volumes))
    {
        return;
    }
    RGBindingSet& published = context.blackboard.add<Published<WorldLightRole>>().bindings;
    auto          set       = probe_set(rs);
    // Captures take the volumes' light but do not reflect probes: theirs would be the last bake's.
    if (!context.view.sky_behind)
    {
        set.count[0] = 0;
    }
    const ScreenInputs* screen = context.blackboard.find<ScreenInputs>();
    RGTextureHandle     light, guide;
    if (set.count[1] > 0 && context.view.sky_behind && context.view.state().needs.surfaces && screen && m_gather)
    {
        add_gather(context, *screen, set, light, guide);
        set.count[2] = 1;
    }
    else
    {
        light = guide = context.builder.import_texture("no_gather", m_no_gather.get());
    }
    published.add("g_volume_light", light);
    published.add("g_volume_guide", guide);
    const FrameUniformAllocator::Allocation block = Renderer::get_frame_allocator().allocate(&set, sizeof(set));
    published.add("g_probes", block.buffer, block.offset);
    published.add("g_probe_cubes",
                  context.builder.import_texture("probe_cubes",
                                                 rs.probe_cubes ? rs.probe_cubes->cubes.get() : m_no_probes.get()));
    published.add("g_volume_data",
                  context.builder.import_buffer("probe_volumes",
                                                rs.probe_volumes ? rs.probe_volumes->data.get() : m_no_volumes.get()));
}

void LuxModule::add_gather(RecordContext& context, const ScreenInputs& screen, const ProbeSet& set,
                           RGTextureHandle& light, RGTextureHandle& guide)
{
    const ViewState& state = context.view.state();
    GatherParams     params{};
    params.inverse_view_projection = inverse_view_projection_at_camera(context.scene.camera, state.jitter);
    params.camera                  = context.scene.camera.position;
    params.pre_exposure            = state.pre_exposure;
    params.size[0]                 = state.width;
    params.size[1]                 = state.height;
    params.half_size[0]            = (state.width + 1) / 2;
    params.half_size[1]            = (state.height + 1) / 2;
    params.count[0]                = set.count[1];
    std::copy(std::begin(set.volumes), std::end(set.volumes), params.volumes);

    RGBuilder&          builder = context.builder;
    const RGTextureDesc desc{params.half_size[0], params.half_size[1], GRIPixelFormat::RGBA16Float, 1, 1, true};
    light                     = builder.create_texture("volume_light", desc);
    guide                     = builder.create_texture("volume_guide", desc);
    const RGBufferHandle data = builder.import_buffer("probe_volumes_gather", context.scene.probe_volumes->data.get());
    builder.read_texture(screen.depth);
    builder.read_texture(screen.normal);
    builder.read_storage_buffer(data);
    builder.write_storage_texture(light);
    builder.write_storage_texture(guide);
    builder.add_compute_pass("VolumeGather",
                             [pipeline = m_gather, params, depth = screen.depth, normal = screen.normal, data, light,
                              guide](const RGResources& resources, GRICommandList& cmd)
                             {
                                 ShaderBinder binder(cmd, *pipeline);
                                 bind_uniform(binder, "g_params", &params, sizeof(params));
                                 binder.texture("g_depth", resources.get(depth));
                                 binder.texture("g_normal", resources.get(normal));
                                 binder.storage_buffer("g_volume_data", resources.get(data));
                                 binder.storage_texture("g_light", resources.get(light));
                                 binder.storage_texture("g_guide", resources.get(guide));
                                 cmd.dispatch((params.half_size[0] + 7) / 8, (params.half_size[1] + 7) / 8, 1);
                             });
}

void LuxModule::record_ray_view(RecordContext& context)
{
    GRIAccelerationStructure* scene  = m_ray_scene.update(context.scene);
    SurfaceImages*            images = context.blackboard.find<SurfaceImages>();
    const bool                probes = context.view.debug_mode == k_volume_view;
    if (!scene || !images || !m_rays || !m_show || !m_show_probes)
    {
        return;
    }
    struct
    {
        Math::Mat4f inverse_view_projection;
        Math::Vec3f camera;
        uint32_t    width, height, pad[3];
    } params{};
    const ViewState& state         = context.view.state();
    params.inverse_view_projection = inverse_view_projection_at_camera(context.scene.camera, {});
    params.camera                  = context.scene.camera.position;
    params.width                   = state.width;
    params.height                  = state.height;

    RGBuilder&     builder = context.builder;
    const uint32_t count   = state.width * state.height;
    const auto     rays    = builder.create_buffer(
        "ray_view_rays", {count * static_cast<uint32_t>(sizeof(GRIRay)), GRIBufferUsage::StorageBuffer});
    const auto hits = builder.create_buffer(
        "ray_view_hits", {count * static_cast<uint32_t>(sizeof(GRIRayHit)), GRIBufferUsage::StorageBuffer});
    const RGTextureHandle out =
        builder.create_texture("ray_view", {state.width, state.height, GRIPixelFormat::RGBA16Float, 1, 1, true});
    const uint32_t groups_x = (state.width + 7) / 8;
    const uint32_t groups_y = (state.height + 7) / 8;

    builder.write_storage_buffer(rays);
    builder.add_compute_pass(
        "RayViewRays",
        [pipeline = m_rays, params, rays, groups_x, groups_y](const RGResources& resources, GRICommandList& cmd)
        {
            ShaderBinder binder(cmd, *pipeline);
            bind_uniform(binder, "g_params", &params, sizeof(params));
            binder.storage_buffer("g_rays", resources.get(rays));
            cmd.dispatch(groups_x, groups_y, 1);
        });
    builder.read_storage_buffer(rays);
    builder.write_storage_buffer(hits);
    builder.add_compute_pass("RayViewTrace",
                             [scene, rays, hits, count](const RGResources& resources, GRICommandList& cmd)
                             { cmd.trace_rays(scene, resources.get(rays), resources.get(hits), count); });
    if (probes)
    {
        const ProbeSet set = probe_set(context.scene);
        VolumeList     list;
        list.count[0] = set.count[1];
        std::copy(std::begin(set.volumes), std::end(set.volumes), list.volumes);
        const RGBufferHandle data = builder.import_buffer(
            "probe_view_data",
            context.scene.probe_volumes ? context.scene.probe_volumes->data.get() : m_no_volumes.get());
        builder.read_storage_buffer(rays);
        builder.read_storage_buffer(hits);
        builder.read_storage_buffer(data);
        builder.write_storage_texture(out);
        builder.add_compute_pass("ProbeViewShow",
                                 [pipeline = m_show_probes, params, list, rays, hits, data, out, groups_x,
                                  groups_y](const RGResources& resources, GRICommandList& cmd)
                                 {
                                     ShaderBinder binder(cmd, *pipeline);
                                     bind_uniform(binder, "g_params", &params, sizeof(params));
                                     bind_uniform(binder, "g_volumes", &list, sizeof(list));
                                     binder.storage_buffer("g_rays", resources.get(rays));
                                     binder.storage_buffer("g_hits", resources.get(hits));
                                     binder.storage_buffer("g_volume_data", resources.get(data));
                                     binder.storage_texture("g_out", resources.get(out));
                                     cmd.dispatch(groups_x, groups_y, 1);
                                 });
        images->color = out;
        return;
    }
    builder.read_storage_buffer(hits);
    builder.write_storage_texture(out);
    builder.add_compute_pass(
        "RayViewShow",
        [pipeline = m_show, params, hits, out, groups_x, groups_y](const RGResources& resources, GRICommandList& cmd)
        {
            ShaderBinder binder(cmd, *pipeline);
            bind_uniform(binder, "g_params", &params, sizeof(params));
            binder.storage_buffer("g_hits", resources.get(hits));
            binder.storage_texture("g_out", resources.get(out));
            cmd.dispatch(groups_x, groups_y, 1);
        });
    images->color = out;
}

void LuxModule::bind_neutral(ShaderBinder& binder) const
{
    const ProbeSet none{};
    bind_uniform(binder, "g_probes", &none, sizeof(none));
    binder.texture("g_probe_cubes", m_no_probes.get());
    binder.storage_buffer("g_volume_data", m_no_volumes.get());
    binder.texture("g_volume_light", m_no_gather.get());
    binder.texture("g_volume_guide", m_no_gather.get());
}

} // namespace Ignis

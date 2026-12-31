#include "igpch.h"
#include "VolumeBake.h"
#include "LuxScene.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/RayTracing/RayTracePass.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"
#include "Ignis/Rendering/Resources/StaticGeometryBatcher.h"

namespace Ignis
{

struct ProbeUpdateParams // as bake_volume.hlsl
{
    GPUProbeVolume volumes[k_max_probe_volumes];
    Math::Vec4f    rotation;
    uint32_t       volume_count, volume, first, probes, rays, lights;
    float          blend;
    uint32_t       live; // probes can sleep
    uint32_t       wake; // sleeping probes are traced too this frame
    uint32_t       pad[3];
};

namespace
{
constexpr uint32_t k_rays       = 128; // a probe and iteration
constexpr uint32_t k_rounds     = 4;   // each sees one bounce more
constexpr uint32_t k_iterations = 4;   // of rotated rays, averaged within a round
constexpr uint32_t k_batch      = 256; // probes, to bound the ray buffers
constexpr uint32_t k_max_lights = 32;  // a shadow ray each a hit
// A frame of the live update, by quality.
struct LiveBudget
{
    uint32_t probes, rays;
};
constexpr LiveBudget k_live_budgets[] = {{64, 128}, {128, 128}, {128, 256}};
constexpr uint32_t   k_sleep_period   = 4; // a sleeping probe is traced one cycle in this many
constexpr uint32_t   k_live_lights    = 8;
constexpr float      k_live_blend     = 0.04f;

GRIBufferPtr storage(uint32_t size, const void* data = nullptr)
{
    GRIBufferDesc desc;
    desc.size  = Math::max(size, 16u);
    desc.usage = GRIBufferUsage::StorageBuffer;
    return RenderSystem::get_gri()->create_buffer(desc, data);
}

template <typename T>
GRIBufferPtr storage(const Vector<T>& items)
{
    const uint32_t size = static_cast<uint32_t>(items.size() * sizeof(T));
    return storage(size, size >= 16 ? items.data() : nullptr);
}

// Uniform over all rotations, from three numbers of a sequence that a bake repeats.
Math::Vec4f random_rotation(uint32_t index)
{
    const auto  part = [index](float step) { return Math::fract(0.5f + step * static_cast<float>(index)); };
    const float u = part(0.8191725f), v = part(0.6710436f), w = part(0.5497005f);
    const float a = Math::sqrt(1.0f - u), b = Math::sqrt(u), tau = 6.28318530718f;
    return {a * Math::sin(tau * v), a * Math::cos(tau * v), b * Math::sin(tau * w), b * Math::cos(tau * w)};
}
} // namespace

SharedPtr<ProbeVolumes> VolumeBake::bake(const RenderScene& rs)
{

    const auto baked = create_shared<ProbeVolumes>();
    for (const ProbeVolumeBox& box : rs.settings.get<LuxScene>().volume_boxes)
    {
        GPUProbeVolume volume{};
        const float*   half = &box.half_extents.x;
        for (int axis = 0; axis < 3; ++axis)
        {
            volume.counts[axis] =
                static_cast<uint32_t>(Math::clamp(Math::ceil(2.0f * half[axis] / box.spacing), 2.0f, 64.0f));
        }
        const uint32_t probes = volume.counts[0] * volume.counts[1] * volume.counts[2];
        if (baked->volumes.size() == k_max_probe_volumes || baked->probes + probes > k_max_volume_probes)
        {
            IG_CORE_WARN("VolumeBaker: a volume is left out, past {} volumes or {} probes", k_max_probe_volumes,
                         k_max_volume_probes);
            continue;
        }
        volume.position    = {box.position.x, box.position.y, box.position.z, 0.0f};
        volume.rotation    = {box.rotation.x, box.rotation.y, box.rotation.z, box.rotation.w};
        volume.half        = {half[0], half[1], half[2], 0.0f};
        volume.first_probe = baked->probes;
        baked->probes += probes;
        baked->volumes.push_back(volume);
    }

    Traced traced;
    if (baked->volumes.empty() || !prepare(rs, k_max_lights, traced))
    {
        return {};
    }

    const Vector<Math::Vec4f> zero(static_cast<size_t>(baked->probes) * k_volume_probe_stride);
    const GRIBufferPtr        previous = storage(zero);
    baked->data                        = storage(zero);

    ProbeUpdateParams params{};
    std::copy(baked->volumes.begin(), baked->volumes.end(), params.volumes);
    params.rays   = k_rays;
    params.lights = traced.light_count;

    RGBuilder builder;
    // Every batch of every volume in a frame of its own, waited for.
    const auto each_batch = [&](const auto& record)
    {
        for (uint32_t v = 0; v < baked->volumes.size(); ++v)
        {
            const GPUProbeVolume& volume = baked->volumes[v];
            const uint32_t        total  = volume.counts[0] * volume.counts[1] * volume.counts[2];
            for (uint32_t first = 0; first < total; first += k_batch)
            {
                params.volume = v;
                params.first  = first;
                params.probes = Math::min(k_batch, total - first);

                Renderer::begin_frame(nullptr);
                const RGBufferHandle data = builder.import_buffer("probe_volumes", baked->data.get());
                record(data);
                builder.execute(RenderSystem::get_command_list());
                Renderer::end_frame();
                RenderSystem::get_gri()->wait_for_frames(0);
            }
        }
    };
    Vector<Math::Vec4f> result(zero.size());
    const uint32_t      bytes = static_cast<uint32_t>(result.size() * sizeof(Math::Vec4f));
    const auto          keep  = [&]
    {
        RenderSystem::get_gri()->read_buffer(baked->data.get(), result.data(), bytes);
        RenderSystem::get_gri()->update_buffer(previous.get(), result.data(), bytes);
    };

    params.rotation = random_rotation(0);
    each_batch([&](RGBufferHandle data) { add_relocation(builder, traced, params, data, previous.get()); });
    keep();

    for (uint32_t round = 0; round < k_rounds; ++round)
    {
        // Nothing bounces off an empty volume, so the first round sees direct light only.
        params.volume_count = round == 0 ? 0u : static_cast<uint32_t>(baked->volumes.size());
        for (uint32_t iteration = 0; iteration < k_iterations; ++iteration)
        {
            params.rotation = random_rotation(round * k_iterations + iteration);
            params.blend    = 1.0f / static_cast<float>(iteration + 1);
            each_batch([&](RGBufferHandle data) { add_update(builder, traced, params, data, previous.get()); });
        }
        keep();
    }
    return baked;
}

void VolumeBake::update(RGBuilder& builder, const RenderScene& rs, const ProbeVolumes& volumes, RGBufferHandle data)
{
    Traced traced;
    if (volumes.volumes.empty() || !prepare(rs, k_live_lights, traced))
    {
        return;
    }
    ProbeUpdateParams params{};
    std::copy(volumes.volumes.begin(), volumes.volumes.end(), params.volumes);
    params.volume_count = static_cast<uint32_t>(volumes.volumes.size());
    params.lights       = traced.light_count;
    params.blend        = k_live_blend;
    params.live         = 1;
    params.rotation     = random_rotation(k_rounds * k_iterations + m_frame++);

    // A slice of one volume, the next one the frame after.
    if (m_cursor >= volumes.probes)
    {
        m_cursor = 0;
        ++m_cycle;
    }
    params.wake       = m_cycle % k_sleep_period == 0;
    const auto& boxes = rs.settings.get<LuxScene>().volume_boxes;
    for (uint32_t v = 0; v < volumes.volumes.size(); ++v)
    {
        const GPUProbeVolume& volume = volumes.volumes[v];
        const uint32_t        total  = volume.counts[0] * volume.counts[1] * volume.counts[2];
        if (m_cursor < volume.first_probe + total)
        {
            const uint32_t   quality = v < boxes.size() ? boxes[v].quality : 1;
            const LiveBudget budget  = k_live_budgets[Math::min(quality, 2u)];
            params.volume            = v;
            params.first             = m_cursor - volume.first_probe;
            params.probes            = Math::min(budget.probes, total - params.first);
            params.rays              = budget.rays;
            break;
        }
    }
    m_cursor += params.probes;
    // It reads what it writes; bound outside the graph, which would take that for a cycle.
    add_update(builder, traced, params, data, volumes.data.get());
    // The frame's commands are encoded after the graph has let go of its passes.
    Renderer::retire(traced.instances);
    Renderer::retire(traced.materials);
    Renderer::retire(traced.lights);
}

bool VolumeBake::prepare(const RenderScene& rs, uint32_t max_lights, Traced& out)
{
    StaticGeometryBatcher& batcher = StaticGeometryBatcher::get();
    batcher.flush_to_gpu();
    out.scene = Renderer::get_ray_scene().update(rs);
    if (!out.scene)
    {
        return false;
    }
    if (!m_generate)
    {
        const PipelineContext context{Renderer::get_config().engine_shaders, 1};
        m_generate    = context.compute("modules/lux/bake_volume.hlsl", "CSGenerate");
        m_shadow_rays = context.compute("modules/lux/bake_volume.hlsl", "CSShadowRays");
        m_shade       = context.compute("modules/lux/bake_volume.hlsl", "CSShade");
        m_blend       = context.compute("modules/lux/bake_volume.hlsl", "CSBlend");
        m_relocate    = context.compute("modules/lux/bake_volume.hlsl", "CSRelocate");
    }
    if (!m_generate || !m_shadow_rays || !m_shade || !m_blend || !m_relocate)
    {
        return false;
    }

    // The sun first, then every local light.
    Vector<GPULightData> lights(rs.lights.begin(), rs.lights.begin() + rs.frame_data.num_directional_lights);
    lights.insert(lights.end(), rs.all_local_lights.begin(), rs.all_local_lights.end());
    if (lights.size() > max_lights)
    {
        lights.resize(max_lights);
    }
    out.light_count = static_cast<uint32_t>(lights.size());
    out.instances   = storage(rs.instance_data);
    out.materials   = storage(rs.materials);
    out.lights      = storage(lights);
    return true;
}

namespace
{

// A dispatch with the kernel's parameters and these buffers; `held` are the graph's.
template <typename Bind>
void add_kernel(RGBuilder& builder, const char* name, const SharedPtr<ComputePipelineEntry>& pipeline,
                const ProbeUpdateParams& params, uint32_t threads, Bind bind)
{
    builder.add_compute_pass(name,
                             [pipeline, params, threads, bind](const RGResources& resources, GRICommandList& cmd)
                             {
                                 ShaderBinder binder(cmd, *pipeline);
                                 bind_uniform(binder, "g_params", &params, sizeof(params));
                                 bind(binder, resources);
                                 cmd.dispatch((threads + 63) / 64, 1, 1);
                             });
}

RGBufferHandle transient(RGBuilder& builder, const char* name, uint32_t size)
{
    return builder.create_buffer(name, {Math::max(size, 16u), GRIBufferUsage::StorageBuffer});
}

} // namespace

void VolumeBake::add_relocation(RGBuilder& builder, const Traced& traced, const ProbeUpdateParams& params,
                                RGBufferHandle data, GRIBuffer* previous)
{
    const uint32_t       count = params.probes * k_rays;
    const RGBufferHandle rays  = transient(builder, "probe_rays", count * sizeof(GRIRay));
    const RGBufferHandle hits  = transient(builder, "probe_hits", count * sizeof(GRIRayHit));

    builder.write_storage_buffer(rays);
    add_kernel(builder, "ProbeRays", m_generate, params, count,
               [rays, previous](ShaderBinder& binder, const RGResources& resources)
               {
                   binder.storage_buffer("g_rays", resources.get(rays));
                   binder.storage_buffer("g_volume_data", previous);
               });
    add_ray_trace_pass(builder, "ProbeTrace", traced.scene, rays, hits, count);
    builder.read_storage_buffer(hits);
    builder.write_storage_buffer(data);
    add_kernel(builder, "ProbeRelocate", m_relocate, params, params.probes,
               [hits, data](ShaderBinder& binder, const RGResources& resources)
               {
                   binder.storage_buffer("g_hits", resources.get(hits));
                   binder.storage_buffer("g_out", resources.get(data));
               });
}

void VolumeBake::add_update(RGBuilder& builder, const Traced& traced, const ProbeUpdateParams& params,
                            RGBufferHandle data, GRIBuffer* previous)
{
    const uint32_t       count       = params.probes * params.rays;
    const uint32_t       shadows     = count * Math::max(traced.light_count, 1u);
    const RGBufferHandle rays        = transient(builder, "probe_rays", count * sizeof(GRIRay));
    const RGBufferHandle hits        = transient(builder, "probe_hits", count * sizeof(GRIRayHit));
    const RGBufferHandle shadow_rays = transient(builder, "probe_shadow_rays", shadows * sizeof(GRIRay));
    const RGBufferHandle shadow_hits = transient(builder, "probe_shadow_hits", shadows * sizeof(GRIRayHit));
    const RGBufferHandle radiance    = transient(builder, "probe_radiance", count * sizeof(Math::Vec4f));

    StaticGeometryBatcher& batcher  = StaticGeometryBatcher::get();
    GRIBuffer*             vertices = batcher.get_global_vb();
    GRIBuffer*             indices  = batcher.get_global_ib();
    const auto             scene    = [traced, vertices, indices](ShaderBinder& binder)
    {
        binder.storage_buffer("g_vertices", vertices);
        binder.storage_buffer("g_indices", indices);
        binder.storage_buffer("g_instances", traced.instances.get());
        binder.storage_buffer("g_materials", traced.materials.get());
        binder.storage_buffer("g_lights", traced.lights.get());
    };

    builder.write_storage_buffer(rays);
    add_kernel(builder, "ProbeRays", m_generate, params, count,
               [rays, previous](ShaderBinder& binder, const RGResources& resources)
               {
                   binder.storage_buffer("g_rays", resources.get(rays));
                   binder.storage_buffer("g_volume_data", previous);
               });
    add_ray_trace_pass(builder, "ProbeTrace", traced.scene, rays, hits, count);
    if (traced.light_count > 0)
    {
        builder.read_storage_buffer(rays);
        builder.read_storage_buffer(hits);
        builder.write_storage_buffer(shadow_rays);
        add_kernel(builder, "ProbeShadowRays", m_shadow_rays, params, count,
                   [scene, rays, hits, shadow_rays](ShaderBinder& binder, const RGResources& resources)
                   {
                       scene(binder);
                       binder.storage_buffer("g_rays", resources.get(rays));
                       binder.storage_buffer("g_hits", resources.get(hits));
                       binder.storage_buffer("g_shadow_rays", resources.get(shadow_rays));
                   });
        add_ray_trace_pass(builder, "ProbeShadowTrace", traced.scene, shadow_rays, shadow_hits,
                           count * traced.light_count);
        builder.read_storage_buffer(shadow_hits);
    }
    else
    {
        builder.write_storage_buffer(shadow_hits); // bound, never read
    }
    builder.read_storage_buffer(rays);
    builder.read_storage_buffer(hits);
    builder.write_storage_buffer(radiance);
    add_kernel(builder, "ProbeShade", m_shade, params, count,
               [scene, rays, hits, shadow_hits, radiance, previous](ShaderBinder& binder, const RGResources& resources)
               {
                   scene(binder);
                   binder.storage_buffer("g_rays", resources.get(rays));
                   binder.storage_buffer("g_hits", resources.get(hits));
                   binder.storage_buffer("g_shadow_hits", resources.get(shadow_hits));
                   binder.storage_buffer("g_radiance", resources.get(radiance));
                   binder.storage_buffer("g_volume_data", previous);
               });
    builder.read_storage_buffer(radiance);
    builder.write_storage_buffer(data);
    add_kernel(builder, "ProbeBlend", m_blend, params, params.probes * k_volume_probe_stride,
               [radiance, data, previous](ShaderBinder& binder, const RGResources& resources)
               {
                   binder.storage_buffer("g_radiance", resources.get(radiance));
                   binder.storage_buffer("g_out", resources.get(data));
                   binder.storage_buffer("g_volume_data", previous);
               });
}

} // namespace Ignis

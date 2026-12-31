#include "igpch.h"
#include "VolumeBaker.h"
#include "CaptureHash.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Resources/StaticGeometryBatcher.h"

namespace Ignis
{

namespace
{
constexpr uint32_t k_rays       = 128; // a probe and iteration
constexpr uint32_t k_rounds     = 4;   // each sees one bounce more
constexpr uint32_t k_iterations = 4;   // of rotated rays, averaged within a round
constexpr uint32_t k_batch      = 256; // probes, to bound the ray buffers
constexpr uint32_t k_max_lights = 32;  // a shadow ray each a hit

struct BakeParams
{
    GPUProbeVolume volumes[k_max_probe_volumes];
    Math::Vec4f    rotation;
    uint32_t       volume_count, volume, first, probes, rays, lights;
    float          blend;
    uint32_t       pad;
};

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

void VolumeBaker::bake(Scene& scene)
{
    m_extractor.prepare(scene);
    const RenderScene& rs = m_extractor.extract(scene, CameraData::identity());

    const auto baked = create_shared<ProbeVolumes>();
    for (const ProbeVolumeBox& box : rs.volume_boxes)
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

    StaticGeometryBatcher& batcher = StaticGeometryBatcher::get();
    batcher.flush_to_gpu();
    GRIAccelerationStructure* traced = baked->volumes.empty() ? nullptr : m_ray_scene.update(rs);
    if (!traced)
    {
        scene.set_probe_volumes(nullptr);
        return;
    }
    const PipelineContext context{Renderer::get_config().engine_shaders, 1};
    if (!m_generate)
    {
        m_generate    = context.compute("modules/lux/bake_volume.hlsl", "CSGenerate");
        m_shadow_rays = context.compute("modules/lux/bake_volume.hlsl", "CSShadowRays");
        m_shade       = context.compute("modules/lux/bake_volume.hlsl", "CSShade");
        m_blend       = context.compute("modules/lux/bake_volume.hlsl", "CSBlend");
        m_relocate    = context.compute("modules/lux/bake_volume.hlsl", "CSRelocate");
    }
    if (!m_generate || !m_shadow_rays || !m_shade || !m_blend || !m_relocate)
    {
        return;
    }

    // The sun first, then every local light.
    Vector<GPULightData> lights(rs.lights.begin(), rs.lights.begin() + rs.frame_data.num_directional_lights);
    lights.insert(lights.end(), rs.all_local_lights.begin(), rs.all_local_lights.end());
    if (lights.size() > k_max_lights)
    {
        IG_CORE_WARN("VolumeBaker: the first {} of {} lights are baked", k_max_lights, lights.size());
        lights.resize(k_max_lights);
    }
    const uint32_t light_count = static_cast<uint32_t>(lights.size());
    const uint32_t shadows     = Math::max(light_count, 1u);

    const GRIBufferPtr instances   = storage(rs.instance_data);
    const GRIBufferPtr materials   = storage(rs.materials);
    const GRIBufferPtr light_data  = storage(lights);
    const uint32_t     ray_count   = k_batch * k_rays;
    const GRIBufferPtr rays        = storage(ray_count * sizeof(GRIRay));
    const GRIBufferPtr hits        = storage(ray_count * sizeof(GRIRayHit));
    const GRIBufferPtr shadow_rays = storage(ray_count * shadows * sizeof(GRIRay));
    const GRIBufferPtr shadow_hits = storage(ray_count * shadows * sizeof(GRIRayHit));
    const GRIBufferPtr radiance    = storage(ray_count * sizeof(Math::Vec4f));

    const Vector<Math::Vec4f> zero(static_cast<size_t>(baked->probes) * k_volume_probe_stride);
    const GRIBufferPtr        previous = storage(zero);
    baked->data                        = storage(zero);

    BakeParams params{};
    std::copy(baked->volumes.begin(), baked->volumes.end(), params.volumes);
    params.rays   = k_rays;
    params.lights = light_count;

    GRIBuffer* vertices = batcher.get_global_vb();
    GRIBuffer* indices  = batcher.get_global_ib();
    // Every batch of every volume in a frame of its own, waited for.
    const auto each_batch = [&](const auto& record)
    {
        for (uint32_t v = 0; v < baked->volumes.size(); ++v)
        {
            const GPUProbeVolume& volume = baked->volumes[v];
            const uint32_t        total  = volume.counts[0] * volume.counts[1] * volume.counts[2];
            for (uint32_t first = 0; first < total; first += k_batch)
            {
                params.volume        = v;
                params.first         = first;
                params.probes        = Math::min(k_batch, total - first);
                const uint32_t count = params.probes * k_rays;

                Renderer::begin_frame(nullptr);
                GRICommandList& cmd     = RenderSystem::get_command_list();
                const auto      uniform = Renderer::get_frame_allocator().allocate(&params, sizeof(params));
                const auto      run     = [&](const SharedPtr<ComputePipelineEntry>& pipeline, uint32_t threads,
                                              std::initializer_list<Pair<const char*, GRIBuffer*>> buffers)
                {
                    // A pass each: ending it orders its writes before the next one reads them.
                    cmd.begin_compute_pass({}, {});
                    {
                        ShaderBinder binder(cmd, *pipeline);
                        binder.uniform_buffer("g_params", uniform.buffer, uniform.offset);
                        for (const auto& [name, buffer] : buffers)
                        {
                            binder.storage_buffer(name, buffer);
                        }
                        cmd.dispatch((threads + 63) / 64, 1, 1);
                    }
                    cmd.end_compute_pass();
                };
                const auto trace = [&](GRIBuffer* from, GRIBuffer* into, uint32_t number)
                {
                    cmd.begin_compute_pass({}, {});
                    cmd.trace_rays(traced, from, into, number);
                    cmd.end_compute_pass();
                };

                record(run, trace, count);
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
    each_batch(
        [&](const auto& run, const auto& trace, uint32_t count)
        {
            run(m_generate, count, {{"g_rays", rays.get()}, {"g_volume_data", previous.get()}});
            trace(rays.get(), hits.get(), count);
            run(m_relocate, params.probes, {{"g_hits", hits.get()}, {"g_out", baked->data.get()}});
        });
    keep();

    for (uint32_t round = 0; round < k_rounds; ++round)
    {
        // Nothing bounces off an empty volume, so the first round sees direct light only.
        params.volume_count = round == 0 ? 0u : static_cast<uint32_t>(baked->volumes.size());
        for (uint32_t iteration = 0; iteration < k_iterations; ++iteration)
        {
            params.rotation = random_rotation(round * k_iterations + iteration);
            params.blend    = 1.0f / static_cast<float>(iteration + 1);
            each_batch(
                [&](const auto& run, const auto& trace, uint32_t count)
                {
                    run(m_generate, count, {{"g_rays", rays.get()}, {"g_volume_data", previous.get()}});
                    trace(rays.get(), hits.get(), count);
                    if (light_count > 0)
                    {
                        run(m_shadow_rays, count,
                            {{"g_rays", rays.get()},
                             {"g_hits", hits.get()},
                             {"g_shadow_rays", shadow_rays.get()},
                             {"g_vertices", vertices},
                             {"g_indices", indices},
                             {"g_instances", instances.get()},
                             {"g_materials", materials.get()},
                             {"g_lights", light_data.get()}});
                        trace(shadow_rays.get(), shadow_hits.get(), count * light_count);
                    }
                    run(m_shade, count,
                        {{"g_rays", rays.get()},
                         {"g_hits", hits.get()},
                         {"g_shadow_hits", shadow_hits.get()},
                         {"g_vertices", vertices},
                         {"g_indices", indices},
                         {"g_instances", instances.get()},
                         {"g_materials", materials.get()},
                         {"g_lights", light_data.get()},
                         {"g_radiance", radiance.get()},
                         {"g_volume_data", previous.get()}});
                    run(m_blend, params.probes * k_volume_probe_stride,
                        {{"g_radiance", radiance.get()},
                         {"g_out", baked->data.get()},
                         {"g_volume_data", previous.get()}});
                });
        }
        keep();
    }
    baked->scene_hash = capture_hash(scene);
    scene.set_probe_volumes(baked);
}

} // namespace Ignis

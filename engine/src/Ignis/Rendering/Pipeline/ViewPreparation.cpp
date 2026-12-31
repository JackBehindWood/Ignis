#include "igpch.h"
#include "Ignis/Rendering/Resources/GlobalEngineCache.h"
#include "Ignis/Rendering/Resources/RenderTexture2D.h"
#include "Ignis/Rendering/Resources/StaticGeometryBatcher.h"
#include "ViewPreparation.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Lighting/LightBuffers.h"
#include "Ignis/Rendering/Passes/LightClusterPass.h"
#include "Ignis/Rendering/Passes/MotionPass.h"
#include "Ignis/Rendering/Pipeline/Jitter.h"
#include "Ignis/Rendering/Passes/ExposurePass.h"
#include <bit>

namespace Ignis
{
namespace
{

constexpr float k_temporal_mip_bias = -0.5f;

constexpr GRIBufferUsage k_storage_dynamic = static_cast<GRIBufferUsage>(
    static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) | static_cast<uint32_t>(GRIBufferUsage::Dynamic));
constexpr GRIBufferUsage k_indirect_dynamic = static_cast<GRIBufferUsage>(
    static_cast<uint32_t>(k_storage_dynamic) | static_cast<uint32_t>(GRIBufferUsage::IndirectBuffer));

// Replaces a buffer too small for `size` with the next power of two, then writes `data` at `offset`.
void upload(GRIBufferPtr& buffer, const void* data, uint32_t size, uint32_t offset = 0,
            GRIBufferUsage usage = k_storage_dynamic)
{
    if (!buffer || buffer->get_size() < offset + size)
    {
        if (buffer)
        {
            Renderer::retire(std::move(buffer));
        }
        GRIBufferDesc desc;
        desc.size  = std::bit_ceil(Math::max(offset + size, 256u));
        desc.usage = usage;
        buffer     = RenderSystem::get_gri()->create_buffer(desc);
    }
    if (size > 0)
    {
        RenderSystem::get_gri()->update_buffer(buffer.get(), data, size, offset);
    }
}

template <typename T>
void upload(GRIBufferPtr& buffer, const Vector<T>& rows)
{
    upload(buffer, rows.data(), static_cast<uint32_t>(rows.size() * sizeof(T)));
}

// What the GPU counted the last time this frame's buffers were used, read before they are rewritten.
void read_cull_stats(ViewState& state)
{
    ViewState::FrameBuffers& buffers = state.frame_buffers();
    state.cull_stats                 = {0, buffers.gpu_instances, buffers.gpu_groups};
    if (buffers.gpu_groups == 0)
    {
        return;
    }
    Vector<DrawIndexedArguments> counted(buffers.gpu_groups);
    RenderSystem::get_gri()->read_buffer(buffers.draw_args.get(), counted.data(),
                                         static_cast<uint32_t>(counted.size() * sizeof(DrawIndexedArguments)));
    for (const DrawIndexedArguments& args : counted)
    {
        state.cull_stats.drawn += args.instance_count;
    }
}

// Lights can outgrow the frame ring, so each view has its own buffers for them.
void upload_view_lights(ViewState& state)
{
    GRIBufferPtr& buffer = state.frame_buffers().lights;
    if (!buffer)
    {
        GRIBufferDesc d;
        d.size  = (k_max_directional_lights + k_max_punctual_lights) * static_cast<uint32_t>(sizeof(GPULightData));
        d.usage = static_cast<GRIBufferUsage>(static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) |
                                              static_cast<uint32_t>(GRIBufferUsage::Dynamic));
        buffer  = RenderSystem::get_gri()->create_buffer(d);
    }
    if (!state.light_data.empty())
    {
        RenderSystem::get_gri()->update_buffer(buffer.get(), state.light_data.data(),
                                               static_cast<uint32_t>(state.light_data.size() * sizeof(GPULightData)));
    }
    state.lights = {buffer.get(), 0};
}

// Whether a material's caster looks the same from the same light every time: a custom vertex shader may read
// anything in the frame.
bool casts_steadily(const Material& material)
{
    const GlobalEngineCache& engine = Renderer::get_global_cache();
    const RenderShader*      vs     = material.get_shadow_entry()->vs.get();
    return vs == engine.get_pbr_vs().get() || vs == engine.get_error_vs().get();
}

// Everything a tile's depth comes from.
uint64_t shadow_hash(const ViewState& state, const RenderScene& rs, const ShadowDraw& draw,
                     const Vector<Pair<const DrawProxy*, const Material*>>& casters)
{
    ShadowHash hash;
    hash.add(draw.view.view_projection);
    hash.add(Renderer::get_pipeline_generation());
    hash.add(rs.scene_revision);
    hash.add(StaticGeometryBatcher::get().get_revision());
    hash.add(RenderTexture2D::get_bindless_revision());
    for (const auto& [proxy, material] : casters)
    {
        hash.add(rs.instance_data[proxy->entity_index].world_matrix);
        hash.add(proxy->slot.first_index);
        hash.add(proxy->slot.index_count);
        hash.add(proxy->slot.base_vertex);
        hash.add(proxy->buffer_id);
        hash.add(proxy->mirrored);
        hash.add(material->get_shadow_entry(draw.view.cascade)->pso.get());
        if (material->is_masked())
        {
            hash.add(material->get_pbr_params());
        }
    }
    return hash.value();
}

void build_shadow_commands(ViewState& state, const RenderScene& rs, Vector<uint32_t>& visible_indices)
{
    RenderResourceCache&                            cache = Renderer::get_resource_cache();
    Vector<Pair<const DrawProxy*, const Material*>> casters;
    for (ShadowDraw& draw : state.shadow_draws)
    {
        draw.first_batch = static_cast<uint32_t>(state.shadow_batches.size());
        casters.clear();
        draw.cacheable = true;
        for (const DrawProxy& proxy : rs.caster_proxies)
        {
            const CullProxy& bounds = rs.cull_proxies[proxy.entity_index];
            if (!casts_into(draw.view, bounds.world_center, bounds.world_radius))
            {
                continue;
            }
            const SharedPtr<Material> mat = cache.find_material(proxy.mat_key);
            if (!mat || !mat->get_shadow_entry())
            {
                continue;
            }
            draw.cacheable = draw.cacheable && casts_steadily(*mat);
            casters.push_back({&proxy, mat.get()});
        }

        draw.hash   = shadow_hash(state, rs, draw, casters);
        draw.cached = draw.cacheable && state.shadow_cache.holds(draw.view, draw.hash);
        if (draw.cached)
        {
            continue;
        }

        for (const auto& [proxy, mat] : casters)
        {
            if (visible_indices.size() >= k_max_view_instances || state.shadow_batches.size() >= k_max_view_batches / 2)
            {
                IG_CORE_WARN("SceneRenderer: too many shadow casters, some shadows are missing");
                draw.cacheable = false;
                break;
            }
            const bool merge = state.shadow_batches.size() > draw.first_batch &&
                               state.shadow_batches.back().pipeline == mat->get_shadow_entry(draw.view.cascade) &&
                               state.shadow_batches.back().buffer_id == proxy->buffer_id &&
                               state.shadow_batches.back().args.first_index == proxy->slot.first_index &&
                               state.shadow_batches.back().mirrored == proxy->mirrored;
            if (!merge)
            {
                DrawBatch batch{};
                batch.args.index_count   = proxy->slot.index_count;
                batch.args.first_index   = proxy->slot.first_index;
                batch.args.base_vertex   = proxy->slot.base_vertex;
                batch.args.base_instance = static_cast<uint32_t>(visible_indices.size());
                batch.pipeline           = mat->get_shadow_entry(draw.view.cascade);
                batch.material           = mat->is_masked() ? mat : nullptr;
                batch.buffer_id          = proxy->buffer_id;
                batch.mirrored           = proxy->mirrored;
                batch.pso_id             = proxy->depth_pso_id;
                state.shadow_batches.push_back(batch);
            }
            state.shadow_batches.back().args.instance_count++;
            visible_indices.push_back(proxy->entity_index);
        }
        draw.batch_count = static_cast<uint32_t>(state.shadow_batches.size()) - draw.first_batch;
    }
}

void build_commands(ViewState& state, const RenderScene& rs)
{
    state.depth_batches.clear();
    state.fwd_batches.clear();

    if (rs.depth_proxies.empty() && rs.fwd_proxies.empty() && rs.caster_proxies.empty())
    {
        return;
    }

    RenderResourceCache& cache = Renderer::get_resource_cache();

    Vector<uint32_t> cpu_visible_indices;
    cpu_visible_indices.reserve(rs.depth_proxies.size() + rs.fwd_proxies.size());
    uint32_t total_visible = 0;

    // The GPU fills the first ranges of the index buffer, one for each group; the CPU's lists follow them.
    Vector<DrawIndexedArguments> all_args;
    uint32_t                     gpu_range = 0;
    if (rs.gpu_culled)
    {
        for (const DrawGroup& group : rs.draw_groups)
        {
            const DrawProxy&          proxy = rs.caster_proxies[group.first];
            const SharedPtr<Material> mat   = cache.find_material(proxy.mat_key);
            all_args.push_back({proxy.slot.index_count, 0, proxy.slot.first_index, proxy.slot.base_vertex, gpu_range});
            gpu_range += group.count;
            if (!mat)
            {
                continue;
            }
            DrawBatch batch{};
            batch.args     = all_args.back();
            batch.pipeline = mat->get_depth_entry();
            batch.material = mat.get();
            batch.mirrored = proxy.mirrored;
            batch.argument = static_cast<uint32_t>(all_args.size()) - 1u;
            state.depth_batches.push_back(batch);
            batch.pipeline = mat->get_pipeline_entry();
            state.fwd_batches.push_back(batch);
        }
        cpu_visible_indices.resize(gpu_range);
    }
    const uint32_t gpu_groups      = static_cast<uint32_t>(all_args.size());
    const size_t   gpu_fwd_batches = state.fwd_batches.size();

    // --- Depth pre-pass (opaques, already sorted front-to-back) ---
    for (const DrawProxy& proxy : rs.depth_proxies)
    {
        if (total_visible >= k_max_instances)
        {
            IG_CORE_ASSERT(false, "SceneRenderer: k_max_instances exceeded in depth pre-pass");
            break;
        }

        SharedPtr<Material> mat = cache.find_material(proxy.mat_key);
        if (!mat)
        {
            continue;
        }

        const PipelineEntry* depth_pipeline = mat->get_depth_entry();

        const bool merge = !state.depth_batches.empty() && state.depth_batches.back().pso_id == proxy.depth_pso_id &&
                           state.depth_batches.back().buffer_id == proxy.buffer_id &&
                           state.depth_batches.back().args.first_index == proxy.slot.first_index &&
                           state.depth_batches.back().mirrored == proxy.mirrored;
        if (!merge)
        {
            DrawBatch batch;
            batch.args.index_count    = proxy.slot.index_count;
            batch.args.instance_count = 0;
            batch.args.first_index    = proxy.slot.first_index;
            batch.args.base_vertex    = proxy.slot.base_vertex;
            batch.args.base_instance  = static_cast<uint32_t>(cpu_visible_indices.size());
            batch.mesh                = nullptr; // global batcher mesh — resolved at draw time
            batch.pipeline            = depth_pipeline;
            batch.material            = mat->is_masked() ? mat.get() : nullptr;
            batch.buffer_id           = proxy.buffer_id;
            batch.mirrored            = proxy.mirrored;
            batch.pso_id              = proxy.depth_pso_id;
            batch.material_id         = 0;
            state.depth_batches.push_back(batch);
        }
        state.depth_batches.back().args.instance_count++;
        cpu_visible_indices.push_back(proxy.entity_index);
        total_visible++;
    }

    // --- Forward pass (already sorted by fwd_key) ---
    for (const DrawProxy& proxy : rs.fwd_proxies)
    {
        if (total_visible >= k_max_instances)
        {
            IG_CORE_ASSERT(false, "SceneRenderer: k_max_instances exceeded in forward pass");
            break;
        }

        SharedPtr<Material> mat = cache.find_material(proxy.mat_key);
        if (!mat)
        {
            continue;
        }

        const bool transparent = proxy.is_transparent;
        const bool merge       = !transparent && !state.fwd_batches.empty() &&
                                 state.fwd_batches.back().buffer_id == proxy.buffer_id &&
                                 state.fwd_batches.back().args.first_index == proxy.slot.first_index &&
                                 state.fwd_batches.back().mirrored == proxy.mirrored &&
                                 state.fwd_batches.back().pso_id == proxy.material_id &&
                                 state.fwd_batches.back().material_id == proxy.material_id;
        if (!merge)
        {
            DrawBatch batch;
            batch.args.index_count    = proxy.slot.index_count;
            batch.args.instance_count = 0;
            batch.args.first_index    = proxy.slot.first_index;
            batch.args.base_vertex    = proxy.slot.base_vertex;
            batch.args.base_instance  = static_cast<uint32_t>(cpu_visible_indices.size());
            batch.mesh                = nullptr;
            batch.pipeline            = mat->get_pipeline_entry();
            batch.material            = mat.get();
            batch.buffer_id           = proxy.buffer_id;
            batch.mirrored            = proxy.mirrored;
            batch.pso_id              = proxy.material_id;
            batch.material_id         = proxy.material_id;
            state.fwd_batches.push_back(batch);
        }
        state.fwd_batches.back().args.instance_count++;
        cpu_visible_indices.push_back(proxy.entity_index);
        total_visible++;
    }

    build_shadow_commands(state, rs, cpu_visible_indices);

    // The GPU's batches already name their arguments.
    const auto add_arguments = [&all_args](Vector<DrawBatch>& batches, size_t first)
    {
        for (size_t i = first; i < batches.size(); ++i)
        {
            batches[i].argument = static_cast<uint32_t>(all_args.size());
            all_args.push_back(batches[i].args);
        }
    };
    add_arguments(state.depth_batches, rs.gpu_culled ? state.depth_batches.size() : 0);
    add_arguments(state.fwd_batches, rs.gpu_culled ? gpu_fwd_batches : 0);
    add_arguments(state.shadow_batches, 0);
    IG_CORE_ASSERT(all_args.size() <= k_max_view_batches, "SceneRenderer: k_max_batches exceeded");
    if (all_args.empty())
    {
        return;
    }

    ViewState::FrameBuffers& buffers = state.frame_buffers();
    const uint32_t           written = static_cast<uint32_t>(cpu_visible_indices.size()) - gpu_range;
    upload(buffers.visible_indices, cpu_visible_indices.data() + gpu_range,
           written * static_cast<uint32_t>(sizeof(uint32_t)), gpu_range * static_cast<uint32_t>(sizeof(uint32_t)));
    upload(buffers.draw_args, all_args.data(), static_cast<uint32_t>(all_args.size() * sizeof(DrawIndexedArguments)), 0,
           k_indirect_dynamic);
    buffers.gpu_groups    = gpu_groups;
    buffers.gpu_instances = gpu_range;
}

void update_history(ViewState& state, const RenderScene& rs)
{
    const uint32_t generation = Renderer::get_pipeline_generation();
    const bool     reset      = state.history_stale || state.history_cuts != state.cuts ||
                                state.history_revision != rs.scene_revision || state.history_generation != generation;
    state.history_stale       = false;
    state.history_cuts        = state.cuts;
    state.history_revision    = rs.scene_revision;
    state.history_generation  = generation;
    state.history_valid       = !reset;
    state.noise_frame         = reset ? 0 : state.noise_frame + 1;
}

void create_screen_targets(ViewState& state)
{
    GRITexture2DDesc desc;
    desc.width             = state.width;
    desc.height            = state.height;
    desc.format            = GRIPixelFormat::RGB10A2Unorm;
    state.screen_normal_rt = RenderSystem::get_gri()->create_texture2d(desc);
    if (state.samples > 1)
    {
        desc.format           = GRIPixelFormat::Depth32Float;
        state.screen_depth_rt = RenderSystem::get_gri()->create_texture2d(desc);
    }
}

void build_motion(ViewState& state, const RenderScene& rs)
{
    state.motion_draws.clear();
    if (!state.temporal && !state.needs.surfaces)
    {
        return;
    }
    if (!state.velocity_rt)
    {
        GRITexture2DDesc desc;
        desc.width        = state.width;
        desc.height       = state.height;
        desc.format       = GRIPixelFormat::RGBA16Float;
        state.velocity_rt = RenderSystem::get_gri()->create_texture2d(desc);
        desc.format       = GRIPixelFormat::R8Unorm;
        state.reactive_rt = RenderSystem::get_gri()->create_texture2d(desc);
    }

    RenderResourceCache&      cache = Renderer::get_resource_cache();
    Vector<GPUMotionInstance> instances;
    const auto                add = [&](const DrawProxy& proxy, const Math::Mat4f& previous)
    {
        const SharedPtr<Material> material = cache.find_material(proxy.mat_key);
        if (!material || instances.size() >= k_max_instances)
        {
            return;
        }
        const PipelineEntry* pipeline = motion_pipeline(*material);
        if (!pipeline)
        {
            return;
        }
        state.motion_draws.push_back({pipeline, proxy.slot, proxy.mirrored});
        const GPUInstanceData& instance = rs.instance_data[proxy.entity_index];
        instances.push_back({instance.world_matrix, previous, instance.material_index, {}});
    };
    // Blended surfaces come after, so they are tested against everything opaque.
    for (const MovedProxy& moved : rs.moved)
    {
        add(moved.proxy, moved.previous_world);
    }
    for (const DrawProxy& proxy : rs.fwd_proxies)
    {
        if (proxy.is_transparent)
        {
            add(proxy, rs.instance_data[proxy.entity_index].world_matrix);
        }
    }
    if (instances.empty())
    {
        return;
    }

    GRIBufferPtr& buffer = state.frame_buffers().motion;
    if (!buffer)
    {
        GRIBufferDesc desc;
        desc.size  = k_max_instances * static_cast<uint32_t>(sizeof(GPUMotionInstance));
        desc.usage = static_cast<GRIBufferUsage>(static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) |
                                                 static_cast<uint32_t>(GRIBufferUsage::Dynamic));
        buffer     = RenderSystem::get_gri()->create_buffer(desc);
    }
    RenderSystem::get_gri()->update_buffer(buffer.get(), instances.data(),
                                           static_cast<uint32_t>(instances.size() * sizeof(GPUMotionInstance)));
}

} // namespace

void prepare_view(SceneView& view, const RenderScene& rs)
{
    ViewState& state = view.state();
    IG_ASSERT(state.color_rt && state.depth_rt && state.ldr_rt, "prepare_view: call resize() first");
    // The sample count follows the shading path, which changes without the view changing size.
    view.resize(state.width, state.height);

    GPUFrameData fd      = rs.frame_data;
    fd.debug_mode        = view.scene_debug_mode();
    state.develop        = rs.develop;
    state.frame_index    = Renderer::get_frame_allocator().get_frame_index();
    state.scene_revision = rs.scene_revision;
    state.temporal =
        view.temporal_aa && view.scene_debug_mode() == 0 && Renderer::get_modules().is_provided<ResolveRole>();
    const ModuleRegistry& modules = Renderer::get_modules();
    state.needs                   = {};
    ViewRequest request{view, rs, state.needs};
    for (const RenderModuleId id : modules.order())
    {
        if (modules.is_enabled(id))
        {
            modules.get(id).configure(request);
        }
    }
    update_history(state, rs);
    prepare_exposure(view);
    // Light is scaled by a power of two near the exposure before it is stored, so night and noon both fit 16 bits.
    const int   stops  = static_cast<int>(Math::floor(state.develop.exposure)) + view.pre_exposure_shift;
    const float pre_ev = static_cast<float>(stops);
    state.pre_exposure = Math::exp2(pre_ev);
    state.develop.exposure -= pre_ev;
    state.sky_scale = rs.sky_radiance * state.pre_exposure;
    fd.exposure     = state.develop.exposure;
    fd.pre_exposure = state.pre_exposure;
    fd.sky_scale    = state.sky_scale;
    fd.sample_count = state.samples;

    PrepareContext preparing{view, rs, fd};
    for (const RenderModuleId id : modules.order())
    {
        if (modules.is_enabled(id))
        {
            modules.get(id).prepare(preparing);
        }
    }

    state.shadow_batches.clear();
    state.shadow_draws.clear();
    state.light_data = rs.lights;
    for (GPULightData& light : state.light_data)
    {
        light.intensity *= state.pre_exposure;
    }
    Vector<GPUShadowView> shadow_data;
    for (const ShadowView& shadow :
         build_shadow_views(rs.camera, rs.shadow_distance, fd, state.light_data, rs.shadow_sources, state.shadow_atlas,
                            state.height, view.delta_time, shadow_data,
                            view.shadow_quality == ShadowQuality::Low ? k_cascade_tile / 2 : k_cascade_tile))
    {
        state.shadow_draws.push_back({shadow, {}, 0, 0});
    }
    state.shadow_views = Renderer::get_frame_allocator().allocate(
        shadow_data.data(), static_cast<uint32_t>(shadow_data.size() * sizeof(GPUShadowView)));
    prepare_light_clusters(state, rs.camera, fd, view.clustered_lights);
    fd.cluster_view_projection = rs.camera.view_projection;
    GPUFrameData overlay       = fd;
    state.jitter               = {0.0f, 0.0f};
    if (!state.temporal || !state.history_valid || state.debug_mode != view.debug_mode)
    {
        state.debug_mode   = view.debug_mode;
        state.jitter_frame = 0;
    }
    const bool        first       = state.jitter_frame == 0;
    const Math::Mat4f view_matrix = rs.camera.view;
    const Math::Vec4f depth_plane{view_matrix.m[2], view_matrix.m[6], view_matrix.m[10], view_matrix.m[14]};
    if (first)
    {
        state.depth_history.invalidate();
    }
    // Without accumulation the colour history is the last lit frame, which only a module that asked reads.
    if (state.temporal ? first : !state.history_valid || !state.needs.lit_history)
    {
        state.color_history.invalidate();
    }
    if (!state.history_valid || (state.temporal && first))
    {
        state.previous_view_projection = rs.camera.view_projection;
        state.previous_depth_plane     = depth_plane;
    }
    // Screen debug views are drawn over the resolved image, where nothing would take the jitter out.
    if (state.temporal)
    {
        // Counted either way: a count of zero starts every history over.
        const Math::Vec2f jitter = jitter_ndc(state.jitter_frame++, state.width, state.height);
        const DebugView*  shown  = Renderer::get_modules().debug_view(view.debug_mode);
        if (!state.needs.surfaces || !shown || !shown->over_resolved)
        {
            state.jitter       = jitter;
            fd.view_projection = offset_clip(rs.camera.view_projection, state.jitter);
        }
    }
    // Jittered frames resolve finer texture detail than one does.
    fd.mip_bias            = state.temporal ? k_temporal_mip_bias : 0.0f;
    fd.shadow_quality      = static_cast<uint32_t>(view.shadow_quality);
    overlay.shadow_quality = fd.shadow_quality;
    // Restarts with the accumulation, which averages the noise out.
    fd.shadow_frame      = state.temporal ? state.jitter_frame : 0;
    overlay.shadow_frame = fd.shadow_frame;
    state.frame          = Renderer::get_frame_allocator().allocate(&fd, sizeof(fd));
    state.overlay_frame  = Renderer::get_frame_allocator().allocate(&overlay, sizeof(overlay));
    upload_view_lights(state);
    for (ShadowDraw& draw : state.shadow_draws)
    {
        GPUFrameData light_frame    = fd;
        light_frame.view_projection = draw.view.view_projection;
        light_frame.sample_count    = 1;
        light_frame.mip_bias        = 0.0f;
        draw.frame                  = Renderer::get_frame_allocator().allocate(&light_frame, sizeof(light_frame));
    }

    const uint32_t entity_count = static_cast<uint32_t>(rs.instance_data.size());
    read_cull_stats(state);
    state.frame_buffers().gpu_groups    = 0;
    state.frame_buffers().gpu_instances = 0;
    if (entity_count > 0)
    {
        IG_CORE_ASSERT(entity_count <= k_max_instances, "SceneRenderer: entity_count exceeds k_max_instances");
        upload(state.frame_buffers().entity_data, rs.instance_data);
        upload(state.frame_buffers().bounds, rs.cull_proxies);
        upload(state.frame_buffers().materials, rs.materials);
    }

    if (state.needs.surfaces && !state.screen_normal_rt)
    {
        create_screen_targets(state);
    }
    build_commands(state, rs);
    build_motion(state, rs);
}

} // namespace Ignis

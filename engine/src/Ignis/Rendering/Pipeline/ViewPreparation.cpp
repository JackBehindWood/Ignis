#include "igpch.h"
#include "Ignis/Rendering/Resources/GlobalEngineCache.h"
#include "Ignis/Rendering/Resources/RenderTexture2D.h"
#include "Ignis/Rendering/Resources/StaticGeometryBatcher.h"
#include "ViewPreparation.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Lighting/LightBuffers.h"
#include "Ignis/Rendering/Passes/LightClusterPass.h"
#include "Ignis/Rendering/Passes/MotionPass.h"
#include "Ignis/Rendering/Pipeline/Jitter.h"
#include "Ignis/Rendering/PostProcess/ExposurePass.h"

namespace Ignis
{
namespace
{

// World metres the air volumes reach: the far plane's corners, as far as the sky's scale lets the last slice stand.
float aerial_range(const RenderScene& rs)
{
    const Math::Mat4f& projection = rs.camera.projection;
    // An orthographic camera's rays do not spread from a point.
    if (!rs.atmosphere || rs.aerial_scale <= 0.0f || projection.m[15] != 0.0f)
    {
        return 0.0f;
    }
    const float longest = k_aerial_max_range * 1000.0f / rs.aerial_scale;
    if (projection.m[10] == 0.0f)
    {
        return longest;
    }
    const float x = 1.0f / projection.m[0];
    const float y = 1.0f / projection.m[5];
    return Math::min(Math::abs(projection.m[14] / projection.m[10]) * Math::sqrt(1.0f + x * x + y * y), longest);
}

// None for an orthographic camera, whose rays do not spread from a point.
GPUFog fog_constants(const RenderScene& rs, const ViewState& state, VolumetricQuality quality)
{
    if (!rs.fog || rs.fog->density <= 0.0f || rs.camera.projection.m[15] != 0.0f)
    {
        return {};
    }
    Math::Vec3f toward_sun = Math::Vec3f::zero();
    Math::Vec3f sun_light  = Math::Vec3f::zero();
    if (!rs.lights.empty() && rs.lights.front().type == LightType::Directional)
    {
        const GPULightData& sun = rs.lights.front();
        toward_sun              = -sun.direction;
        sun_light               = sun.color * (sun.intensity * sun.volumetric * state.pre_exposure);
    }
    GPUFog         fog    = make_fog(*rs.fog, rs.camera.position.y, toward_sun, sun_light, state.sky_scale);
    const uint32_t tile   = fog_grid(quality).tile;
    const auto     extent = [tile](uint32_t pixels)
    { return static_cast<float>(pixels) / static_cast<float>((pixels + tile - 1) / tile * tile); };
    fog.volume = {Math::max(rs.fog->volumetric_distance, 1.0f), extent(state.width), extent(state.height), 0.0f};
    return fog;
}

constexpr float k_temporal_mip_bias = -0.5f;

void ensure_gpu_buffers(ViewState& state)
{
    if (!state.frame_buffers().entity_data)
    {
        GRIBufferDesc d;
        d.size  = k_max_instances * static_cast<uint32_t>(sizeof(GPUInstanceData));
        d.usage = static_cast<GRIBufferUsage>(static_cast<uint32_t>(GRIBufferUsage::VertexBuffer) |
                                              static_cast<uint32_t>(GRIBufferUsage::Dynamic));
        state.frame_buffers().entity_data = RenderSystem::get_gri()->create_buffer(d);
    }
    if (!state.frame_buffers().cull_input)
    {
        GRIBufferDesc d;
        d.size                           = k_max_instances * static_cast<uint32_t>(sizeof(GPUCullInstance));
        d.usage                          = GRIBufferUsage::StorageBuffer;
        state.frame_buffers().cull_input = RenderSystem::get_gri()->create_buffer(d);
    }
    if (!state.frame_buffers().visible_indices)
    {
        GRIBufferDesc d;
        d.size  = k_max_view_instances * static_cast<uint32_t>(sizeof(uint32_t));
        d.usage = static_cast<GRIBufferUsage>(static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) |
                                              static_cast<uint32_t>(GRIBufferUsage::Dynamic));
        state.frame_buffers().visible_indices = RenderSystem::get_gri()->create_buffer(d);
    }
    if (!state.frame_buffers().gpu_cull_visible)
    {
        GRIBufferDesc d;
        d.size  = k_max_instances * 2u * static_cast<uint32_t>(sizeof(uint32_t));
        d.usage = static_cast<GRIBufferUsage>(static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) |
                                              static_cast<uint32_t>(GRIBufferUsage::Dynamic));
        state.frame_buffers().gpu_cull_visible = RenderSystem::get_gri()->create_buffer(d);
    }
    if (!state.frame_buffers().atomic_counter)
    {
        GRIBufferDesc d;
        d.size  = static_cast<uint32_t>(sizeof(uint32_t));
        d.usage = static_cast<GRIBufferUsage>(static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) |
                                              static_cast<uint32_t>(GRIBufferUsage::Dynamic));
        state.frame_buffers().atomic_counter = RenderSystem::get_gri()->create_buffer(d);
    }
    if (!state.frame_buffers().draw_args)
    {
        GRIBufferDesc d;
        d.size  = k_max_view_batches * static_cast<uint32_t>(sizeof(DrawIndexedArguments));
        d.usage = static_cast<GRIBufferUsage>(static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) |
                                              static_cast<uint32_t>(GRIBufferUsage::IndirectBuffer) |
                                              static_cast<uint32_t>(GRIBufferUsage::Dynamic));
        state.frame_buffers().draw_args = RenderSystem::get_gri()->create_buffer(d);
    }
    if (!state.frame_buffers().cull_constants)
    {
        GRIBufferDesc d;
        d.size  = static_cast<uint32_t>(sizeof(GPUCullConstants));
        d.usage = static_cast<GRIBufferUsage>(static_cast<uint32_t>(GRIBufferUsage::UniformBuffer) |
                                              static_cast<uint32_t>(GRIBufferUsage::Dynamic));
        state.frame_buffers().cull_constants = RenderSystem::get_gri()->create_buffer(d);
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
                               state.shadow_batches.back().pso_id == proxy->depth_pso_id &&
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
            batch.args.base_instance  = total_visible;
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
            batch.args.base_instance  = total_visible;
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

    if (cpu_visible_indices.empty())
    {
        return;
    }

    IG_CORE_ASSERT(state.frame_buffers().visible_indices && state.frame_buffers().draw_args,
                   "SceneRenderer: GPU buffers not allocated");

    RenderSystem::get_gri()->update_buffer(state.frame_buffers().visible_indices.get(), cpu_visible_indices.data(),
                                           static_cast<uint32_t>(cpu_visible_indices.size() * sizeof(uint32_t)));

    const uint32_t total_batches =
        static_cast<uint32_t>(state.depth_batches.size() + state.fwd_batches.size() + state.shadow_batches.size());
    IG_CORE_ASSERT(total_batches <= k_max_view_batches, "SceneRenderer: k_max_batches exceeded");

    Vector<DrawIndexedArguments> all_args;
    all_args.reserve(total_batches);
    for (const DrawBatch& b : state.depth_batches)
    {
        all_args.push_back(b.args);
    }
    for (const DrawBatch& b : state.fwd_batches)
    {
        all_args.push_back(b.args);
    }
    for (const DrawBatch& b : state.shadow_batches)
    {
        all_args.push_back(b.args);
    }

    RenderSystem::get_gri()->update_buffer(state.frame_buffers().draw_args.get(), all_args.data(),
                                           static_cast<uint32_t>(total_batches * sizeof(DrawIndexedArguments)));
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
    if (!state.temporal && !state.screen)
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
        state.motion_draws.push_back({pipeline, material.get(), proxy.slot, proxy.mirrored});
        instances.push_back({rs.instance_data[proxy.entity_index].world_matrix, previous});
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

    GPUFrameData fd = rs.frame_data;
    fd.debug_mode   = view.scene_debug_mode();
    state.post      = rs.post;
    if (!view.post_effects)
    {
        PostSettings plain;
        plain.exposure      = rs.post.exposure;
        plain.auto_exposure = rs.post.auto_exposure;
        plain.metering      = rs.post.metering;
        plain.compensation  = rs.post.compensation;
        plain.min_ev        = rs.post.min_ev;
        plain.max_ev        = rs.post.max_ev;
        plain.speed_up      = rs.post.speed_up;
        plain.speed_down    = rs.post.speed_down;
        plain.low_percent   = rs.post.low_percent;
        plain.high_percent  = rs.post.high_percent;
        plain.tonemapper    = rs.post.tonemapper;
        plain.agx_look      = rs.post.agx_look;
        plain.bloom         = false;
        plain.lut_strength  = 0.0f;
        state.post          = plain;
    }
    state.colour_lut      = rs.colour_lut;
    state.screen_settings = rs.screen;
    // The material and direct light views show nothing the effects change.
    const uint32_t shown = view.scene_debug_mode();
    state.screen         = view.screen_effects && rs.screen.any() && (shown == 0 || shown >= 9);
    const bool sunlit    = std::any_of(rs.lights.begin(), rs.lights.end(), [](const GPULightData& light)
                                       { return light.type == LightType::Directional && light.shadow_index >= 0; });
    state.contact     = view.screen_effects && view.shadow_quality != ShadowQuality::Low && rs.contact_length > 0.0f &&
                        sunlit && (shown == 0 || shown == k_shadow_debug_mode);
    state.frame_index = Renderer::get_frame_allocator().get_frame_index();
    state.scene_revision = rs.scene_revision;
    update_history(state, rs);
    prepare_exposure(view);
    // Light is scaled by a power of two near the exposure before it is stored, so night and noon both fit 16 bits.
    const int   stops  = static_cast<int>(std::floor(state.post.exposure)) + view.pre_exposure_shift;
    const float pre_ev = static_cast<float>(stops);
    state.pre_exposure = std::exp2(pre_ev);
    state.post.exposure -= pre_ev;
    state.sky_scale            = rs.sky_radiance * state.pre_exposure;
    fd.exposure                = state.post.exposure;
    fd.pre_exposure            = state.pre_exposure;
    fd.sky_scale               = state.sky_scale;
    state.fog                  = fog_constants(rs, state, view.volumetric_quality);
    fd.fog                     = state.fog;
    fd.screen_direct_occlusion = state.screen ? Math::clamp(rs.screen.ao_direct, 0.0f, 1.0f) : 0.0f;
    fd.screen_gi               = state.screen && rs.screen.gi ? 1.0f : 0.0f;
    fd.sample_count            = state.samples;

    state.atmosphere.aerial_range = aerial_range(rs);
    fd.aerial_inverse_range       = state.atmosphere.aerial_range > 0.0f ? 1.0f / state.atmosphere.aerial_range : 0.0f;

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
    state.temporal             = view.temporal_aa && view.scene_debug_mode() == 0;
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
    if (first || !state.temporal)
    {
        state.fog_history.invalidate();
    }
    // Without accumulation the colour history is the last lit frame, which screen space effects alone read.
    if (!state.history_valid || !state.screen)
    {
        state.ambient_history.invalidate();
        state.reflection_history.invalidate();
    }
    if (state.temporal ? first : !state.history_valid || !state.screen || !rs.screen.reads_lit_colour())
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
        if (!state.screen || view.screen_debug_mode() == 0)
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

    // Upload instance data and cull proxies to persistent GPU buffers.
    const uint32_t entity_count = static_cast<uint32_t>(rs.instance_data.size());
    if (entity_count > 0)
    {
        ensure_gpu_buffers(state);
        IG_CORE_ASSERT(entity_count <= k_max_instances, "SceneRenderer: entity_count exceeds k_max_instances");

        for (uint32_t i = 0; i < entity_count; ++i)
        {
            RenderSystem::get_gri()->update_buffer(state.frame_buffers().entity_data.get(), &rs.instance_data[i],
                                                   static_cast<uint32_t>(sizeof(GPUInstanceData)),
                                                   i * static_cast<uint32_t>(sizeof(GPUInstanceData)));
        }

        for (uint32_t i = 0; i < entity_count; ++i)
        {
            const CullProxy& proxy = rs.cull_proxies[i];
            GPUCullInstance  ci;
            ci.world_center = proxy.world_center;
            ci.world_radius = proxy.world_radius;
            ci.entity_index = i;
            ci._pad[0] = ci._pad[1] = ci._pad[2] = 0;
            RenderSystem::get_gri()->update_buffer(state.frame_buffers().cull_input.get(), &ci,
                                                   static_cast<uint32_t>(sizeof(GPUCullInstance)),
                                                   i * static_cast<uint32_t>(sizeof(GPUCullInstance)));
        }

        GPUCullConstants cc;
        for (int32_t i = 0; i < 6; ++i)
        {
            cc.planes[i].normal = Math::Vec3f(rs.frustum.planes[i].x, rs.frustum.planes[i].y, rs.frustum.planes[i].z);
            cc.planes[i].d      = rs.frustum.planes[i].w;
        }
        cc.instance_count = entity_count;
        cc._pad[0] = cc._pad[1] = cc._pad[2] = 0;
        RenderSystem::get_gri()->update_buffer(state.frame_buffers().cull_constants.get(), &cc,
                                               sizeof(GPUCullConstants));

        const uint32_t zero = 0;
        RenderSystem::get_gri()->update_buffer(state.frame_buffers().atomic_counter.get(), &zero, sizeof(uint32_t));
    }

    if (state.screen && !state.screen_normal_rt)
    {
        create_screen_targets(state);
    }
    build_commands(state, rs);
    build_motion(state, rs);
}

} // namespace Ignis

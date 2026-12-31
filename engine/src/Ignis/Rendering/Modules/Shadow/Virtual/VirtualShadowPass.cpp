#include "igpch.h"
#include "VirtualShadowPass.h"
#include "Ignis/Rendering/Core/PipelineEntry.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/GRI/GRI.h"
#include "Ignis/Rendering/Lighting/LightBuffers.h"
#include "Ignis/Rendering/Lighting/ShadowCache.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Passes/DeferredLightingPass.h"
#include "Ignis/Rendering/Passes/LitPass.h"
#include "Ignis/Rendering/Passes/PassCommon.h"
#include "Ignis/Rendering/Pipeline/Jitter.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGBlackboard.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"
#include "Ignis/Rendering/Resources/RenderTexture2D.h"
#include "Ignis/Rendering/Resources/StaticGeometryBatcher.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

namespace Ignis
{

namespace
{

constexpr GRIBufferUsage k_storage  = static_cast<GRIBufferUsage>(static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) |
                                                                  static_cast<uint32_t>(GRIBufferUsage::Dynamic));
constexpr GRIBufferUsage k_indirect = static_cast<GRIBufferUsage>(
    static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) | static_cast<uint32_t>(GRIBufferUsage::IndirectBuffer) |
    static_cast<uint32_t>(GRIBufferUsage::Dynamic));

struct UpdateConstants
{
    uint32_t page_count, sphere_count, frame, all_dirty;
};

struct AllocateConstants
{
    uint32_t page_count, frame, coarse_only, pad;
};

struct MarkConstants
{
    Math::Mat4f inverse_view_projection;
    float       depth_size[2];
    uint32_t    half_size[2];
    float       pixel_size;
    uint32_t    sun_levels;
    uint32_t    pad[2];
};

struct DebugConstants
{
    Math::Mat4f inverse_view_projection;
    uint32_t    size[2];
    float       pixel_size;
    uint32_t    sun_levels;
    uint32_t    frame;
    uint32_t    pad[3];
};

GRIBufferPtr make_buffer(uint32_t bytes, GRIBufferUsage usage = k_storage)
{
    GRIBufferDesc desc;
    desc.size                    = Math::max(bytes, 256u);
    desc.usage                   = usage;
    GRIBufferPtr          buffer = RenderSystem::get_gri()->create_buffer(desc);
    const Vector<uint8_t> zero(desc.size, 0);
    RenderSystem::get_gri()->update_buffer(buffer.get(), zero.data(), desc.size);
    return buffer;
}

void write_buffer(GRIBufferPtr& buffer, const void* data, uint32_t bytes, GRIBufferUsage usage = k_storage)
{
    if (!buffer || buffer->get_size() < bytes)
    {
        if (buffer)
        {
            Renderer::retire(std::move(buffer));
        }
        buffer = make_buffer(std::bit_ceil(Math::max(bytes, 256u)), usage);
    }
    if (bytes > 0)
    {
        RenderSystem::get_gri()->update_buffer(buffer.get(), data, bytes);
    }
}

void create_pool(VirtualShadowState& state, uint32_t page_count)
{
    if (state.page_count == page_count)
    {
        return;
    }
    state.page_count = page_count;
    // As near square as a power of two allows.
    const uint32_t bits = static_cast<uint32_t>(std::bit_width(page_count) - 1);
    state.across        = 1u << ((bits + 1) / 2);
    state.down          = 1u << (bits / 2);

    GRITexture2DDesc desc;
    desc.width  = state.across * k_vsm_page_texels;
    desc.height = state.down * k_vsm_page_texels;
    desc.format = GRIPixelFormat::Depth32Float;
    state.pool  = RenderSystem::get_gri()->create_texture2d(desc);

    state.pages   = make_buffer(page_count * sizeof(GPUPhysicalPage));
    state.table   = make_buffer(k_vsm_entries * sizeof(uint32_t));
    state.request = make_buffer(k_vsm_entries * sizeof(uint32_t));
    state.free    = make_buffer(page_count * 3 * sizeof(uint32_t));
    state.counts  = make_buffer(k_vsm_counts * sizeof(uint32_t));
    state.mask    = make_buffer(k_vsm_mask_words * sizeof(uint32_t));
    state.dirty   = make_buffer(page_count * sizeof(uint32_t));
    if (!state.instances)
    {
        state.instances      = make_buffer(k_vsm_max_pairs * sizeof(uint32_t));
        state.instance_pages = make_buffer(k_vsm_max_pairs * sizeof(uint32_t));
    }
}

uint32_t pool_pages(const SceneView& view)
{
    static constexpr uint32_t k_pages[] = {1024, 2048, 4096};
    return view.virtual_shadow_pages ? std::bit_floor(view.virtual_shadow_pages)
                                     : k_pages[static_cast<uint32_t>(view.shadow_quality)];
}

// What a page's depth comes from besides its casters and its light.
uint64_t revision_of(const SceneView& view, const RenderScene& rs)
{
    ShadowHash hash;
    hash.add(Renderer::get_pipeline_generation());
    hash.add(rs.scene_revision);
    hash.add(StaticGeometryBatcher::get().get_revision());
    hash.add(RenderTexture2D::get_bindless_revision());
    hash.add(pool_pages(view));
    return hash.value();
}

// Casters a vertex shader of their own may move are redrawn every frame.
void add_unsteady(const RenderScene& rs, Vector<CullProxy>& changed)
{
    const RenderShader* pbr = Renderer::get_global_cache().get_pbr_vs().get();
    for (const DrawGroup& group : rs.draw_groups)
    {
        const SharedPtr<Material> mat =
            Renderer::get_resource_cache().find_material(rs.caster_proxies[group.first].mat_key);
        if (!mat || !mat->get_shadow_entry() || mat->get_shadow_entry()->vs.get() == pbr)
        {
            continue;
        }
        for (uint32_t i = group.first; i < group.first + group.count; ++i)
        {
            changed.push_back(rs.cull_proxies[rs.caster_proxies[i].entity_index]);
        }
    }
}

} // namespace

VirtualShadowPipelines create_virtual_shadow_pipelines(PipelineContext& context)
{
    VirtualShadowPipelines p;
    const char*            update = "modules/shadow/virtual/update.hlsl";
    const char*            alloc  = "modules/shadow/virtual/allocate.hlsl";
    p.reset                       = context.compute(update, "ClearMain");
    p.update                      = context.compute(update, "PagesMain");
    p.mark                        = context.compute("modules/shadow/virtual/mark.hlsl");
    p.candidates                  = context.compute(alloc, "CandidatesMain");
    p.allocate                    = context.compute(alloc, "AllocateMain");
    p.clean                       = context.compute(alloc, "CleanMain");
    p.cull.reset                  = context.compute("compute/cull_pages.hlsl", "ResetMain");
    p.cull.count                  = context.compute("compute/cull_pages.hlsl", "CountMain");
    p.cull.place                  = context.compute("compute/cull_pages.hlsl", "PlaceMain");
    p.cull.fill                   = context.compute("compute/cull_pages.hlsl", "FillMain");

    const Path              clear = context.shaders / "modules/shadow/virtual/clear.hlsl";
    SharedPtr<RenderShader> vs    = ShaderCache::get().get_or_compile(clear, GRIShaderStage::Vertex, {});
    if (vs)
    {
        GRIDepthStencilDesc depth;
        depth.depth_func = GRICompareFunc::Always;
        GRIRasterDesc raster;
        raster.cull_mode = GRICullMode::None;
        p.clear          = Renderer::get_material_factory().get_or_create(
            vs, nullptr, "", RenderTargetLayout::single(GRIPixelFormat::Unknown, GRIPixelFormat::Depth32Float), depth,
            raster, {});
    }
    p.off = make_buffer(256);
    return p;
}

void bind_no_virtual_shadows(ShaderBinder& binder, const VirtualShadowPipelines& pipelines)
{
    binder.texture("g_vsm_pool", Renderer::get_black_texture());
    for (const char* name : {"g_vsm_header", "g_vsm_maps", "g_vsm_table", "g_vsm_pages"})
    {
        binder.storage_buffer(name, pipelines.off.get());
    }
}

void prepare_virtual_shadows(RecordContext& context, VirtualShadowState& state, const VirtualShadowPipelines& pipelines,
                             RGBindingSet& published)
{
    SceneView&         view = context.view;
    ViewState&         vs   = view.state();
    const RenderScene& rs   = context.scene;
    create_pool(state, pool_pages(view));
    // The atlases are not used beside the pool.
    vs.shadow_cascade_rt.reset();
    vs.shadow_local_rt.reset();

    const Math::Vec3f* sun = nullptr;
    Math::Vec3f        direction;
    for (const GPULightData& light : vs.light_data)
    {
        if (light.type == LightType::Directional && light.shadow_index >= 0)
        {
            direction = light.direction.normalized();
            sun       = &direction;
            break;
        }
    }
    Vector<ShadowView> faces;
    for (const ShadowDraw& draw : vs.shadow_draws)
    {
        faces.push_back(draw.view);
    }
    const float              pixel = 2.0f / (rs.camera.projection.m[5] * static_cast<float>(vs.height));
    VirtualShadowMaps::Frame frame = state.maps.update(rs.camera, rs.shadow_distance, sun, faces, rs,
                                                       revision_of(view, rs), state.across, state.down, pixel);
    add_unsteady(rs, frame.changed);

    auto& buffers = state.frames[vs.frame_index];
    write_buffer(buffers.maps, frame.maps.data(), static_cast<uint32_t>(frame.maps.size() * sizeof(GPUVirtualMap)));
    write_buffer(buffers.header, frame.header.data(), static_cast<uint32_t>(frame.header.size() * sizeof(uint32_t)));
    const Vector<CullProxy>& spheres = frame.changed;
    write_buffer(buffers.spheres, spheres.data(), static_cast<uint32_t>(spheres.size() * sizeof(CullProxy)));
    state.maps.set_frame(spheres.size(), frame.all_dirty);

    RGBuilder& builder  = context.builder;
    state.pool_handle   = builder.import_texture("shadow_pages", state.pool.get());
    state.pages_handle  = builder.import_buffer("shadow_page_list", state.pages.get(), k_storage);
    state.table_handle  = builder.import_buffer("shadow_page_table", state.table.get(), k_storage);
    state.maps_handle   = builder.import_buffer("shadow_maps", buffers.maps.get(), k_storage);
    state.header_handle = builder.import_buffer("shadow_map_header", buffers.header.get(), k_storage);
    published.add("g_vsm_pool", state.pool_handle);
    published.add("g_vsm_header", state.header_handle);
    published.add("g_vsm_maps", state.maps_handle);
    published.add("g_vsm_table", state.table_handle);
    published.add("g_vsm_pages", state.pages_handle);
    state.active = true;
}

void add_virtual_shadow_passes(RecordContext& context, VirtualShadowState& state,
                               const VirtualShadowPipelines& pipelines)
{
    SceneView&           view    = context.view;
    ViewState&           vs      = view.state();
    const RenderScene&   rs      = context.scene;
    RGBuilder&           builder = context.builder;
    const SurfaceImages* images  = context.blackboard.find<SurfaceImages>();
    if (!state.active || !images || !images->flat_depth.is_valid() || rs.instance_data.empty())
    {
        return;
    }
    state.active  = false;
    auto& buffers = state.frames[vs.frame_index];

    const UpdateConstants update{state.page_count, state.maps.changed_count(), ++state.frame,
                                 state.maps.all_dirty() ? 1u : 0u};

    MarkConstants mark{};
    mark.inverse_view_projection = inverse_view_projection_at_camera(rs.camera, vs.jitter);
    mark.depth_size[0]           = static_cast<float>(vs.width);
    mark.depth_size[1]           = static_cast<float>(vs.height);
    mark.half_size[0]            = (vs.width + 1) / 2;
    mark.half_size[1]            = (vs.height + 1) / 2;
    mark.pixel_size              = 2.0f / (rs.camera.projection.m[5] * static_cast<float>(vs.height));
    mark.sun_levels              = state.maps.sun_levels();

    const RGBufferHandle request = builder.import_buffer("shadow_requests", state.request.get(), k_storage);
    const RGBufferHandle free    = builder.import_buffer("shadow_free", state.free.get(), k_storage);
    const RGBufferHandle counts  = builder.import_buffer("shadow_counts", state.counts.get(), k_storage);
    const RGBufferHandle mask    = builder.import_buffer("shadow_dirty_bits", state.mask.get(), k_storage);
    const RGBufferHandle dirty   = builder.import_buffer("shadow_dirty_pages", state.dirty.get(), k_storage);

    const RGBufferHandle   pages = state.pages_handle, table = state.table_handle, maps = state.maps_handle;
    const RGBufferHandle   header   = state.header_handle;
    const RGTextureHandle  depth    = images->flat_depth;
    const LightingHandles* lighting = context.blackboard.find<LightingHandles>();
    const RGBufferHandle   clusters = lighting ? lighting->clusters : RGBufferHandle{};
    GRIBuffer*             spheres  = buffers.spheres.get();

    for (const RGBufferHandle buffer : {pages, table, request, free, counts, mask, dirty})
    {
        builder.write_storage_buffer(buffer);
    }
    builder.read_storage_texture(depth);
    builder.read_storage_buffer(maps);
    builder.read_storage_buffer(header);
    if (clusters.is_valid())
    {
        builder.read_storage_buffer(clusters);
    }
    builder.add_compute_pass("ShadowPages",
                             [&vs, &pipelines, update, mark, depth, clusters, spheres, pages, table, maps, header,
                              request, free, counts, mask, dirty](const RGResources& resources, GRICommandList& cmd)
                             {
                                 AllocateConstants allocate{update.page_count, update.frame, 1u, 0u};
                                 const auto        bind = [&](ShaderBinder& binder)
                                 {
                                     binder.storage_buffer("g_maps", resources.get(maps));
                                     binder.storage_buffer("g_pages", resources.get(pages));
                                     binder.storage_buffer("g_table", resources.get(table));
                                     binder.storage_buffer("g_request", resources.get(request));
                                     binder.storage_buffer("g_free", resources.get(free));
                                     binder.storage_buffer("g_counts", resources.get(counts));
                                     binder.storage_buffer("g_mask", resources.get(mask));
                                     binder.storage_buffer("g_dirty", resources.get(dirty));
                                     binder.storage_buffer("g_spheres", spheres);
                                 };
                                 const auto barriers = [&]()
                                 {
                                     for (const RGBufferHandle buffer : {pages, table, request, free, counts, mask})
                                     {
                                         cmd.memory_barrier(resources.get(buffer), GRIAccessFlags::ComputeWrite,
                                                            GRIAccessFlags::ComputeRead);
                                     }
                                 };
                                 const auto run = [&](const ComputePipelineEntry& pipeline, uint32_t threads)
                                 {
                                     ShaderBinder binder(cmd, pipeline);
                                     bind_uniform(binder, "g_update", &update, sizeof(update));
                                     bind_uniform(binder, "g_allocate", &allocate, sizeof(allocate));
                                     bind(binder);
                                     cmd.dispatch((threads + 63u) / 64u, 1, 1);
                                     barriers();
                                 };
                                 run(*pipelines.reset, k_vsm_entries);
                                 run(*pipelines.update, update.page_count);
                                 {
                                     ShaderBinder binder(cmd, *pipelines.mark);
                                     bind_uniform(binder, "g_mark", &mark, sizeof(mark));
                                     bind_lights(binder, vs.lights,
                                                 clusters.is_valid() ? resources.get(clusters) : nullptr,
                                                 &vs.shadow_views);
                                     binder.uniform_buffer("g_frame", vs.frame.buffer, vs.frame.offset);
                                     binder.storage_texture("g_depth", resources.get(depth));
                                     binder.storage_buffer("g_maps", resources.get(maps));
                                     binder.storage_buffer("g_header", resources.get(header));
                                     binder.storage_buffer("g_request", resources.get(request));
                                     cmd.dispatch((mark.half_size[0] + 7u) / 8u, (mark.half_size[1] + 7u) / 8u, 1);
                                     barriers();
                                 }
                                 run(*pipelines.candidates, update.page_count);
                                 // Coarse pages first, so that a full pool loses detail before it loses a shadow.
                                 run(*pipelines.allocate, k_vsm_entries);
                                 allocate.coarse_only = 0u;
                                 run(*pipelines.allocate, k_vsm_entries);
                             });

    // One draw per group, for every page of every light.
    Vector<DrawIndexedArguments>             args;
    Vector<Pair<const PipelineEntry*, bool>> batches;
    args.reserve(rs.draw_groups.size());
    for (const DrawGroup& group : rs.draw_groups)
    {
        const DrawProxy&          proxy = rs.caster_proxies[group.first];
        const SharedPtr<Material> mat   = Renderer::get_resource_cache().find_material(proxy.mat_key);
        args.push_back({proxy.slot.index_count, 0, proxy.slot.first_index, proxy.slot.base_vertex, 0});
        batches.push_back({mat ? mat->get_paged_shadow_entry() : nullptr, proxy.mirrored});
    }
    if (args.empty())
    {
        return;
    }
    const uint32_t group_count = static_cast<uint32_t>(args.size());
    write_buffer(buffers.args, args.data(), group_count * sizeof(DrawIndexedArguments), k_indirect);
    if (state.group_capacity < group_count)
    {
        state.group_capacity = std::bit_ceil(group_count);
        if (state.groups)
        {
            Renderer::retire(std::move(state.groups));
        }
        state.groups = make_buffer(state.group_capacity * 2 * sizeof(uint32_t));
    }

    PagedDraws draws;
    draws.instances = builder.import_buffer("shadow_instances", state.instances.get(), k_storage);
    draws.pages     = builder.import_buffer("shadow_instance_pages", state.instance_pages.get(), k_storage);
    draws.args      = builder.import_buffer("shadow_page_args", buffers.args.get(), k_indirect);
    draws.groups    = builder.import_buffer("shadow_groups", state.groups.get(), k_storage);
    draws.counts    = counts;
    draws.maps      = maps;
    draws.mask      = mask;
    draws.table     = table;

    Vector<PagedCullView>        views;
    const Vector<GPUVirtualMap>& frame_maps = state.maps.frame().maps;
    for (uint32_t i = 0; i < k_vsm_slots; ++i)
    {
        if (!frame_maps[i].active)
        {
            continue;
        }
        PagedCullView cull{Math::extract_frustum(frame_maps[i].view_projection), i};
        if (i < k_vsm_local_first)
        {
            // Anything between the sun and the map still shadows it.
            cull.frustum.planes[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        }
        views.push_back(cull);
    }
    if (views.empty())
    {
        return;
    }
    add_paged_cull_pass(vs, builder, pipelines.cull, draws, static_cast<uint32_t>(rs.instance_data.size()), group_count,
                        k_vsm_max_pairs, views);

    // The casters return world positions; each page's matrix places them.
    GPUFrameData world_frame    = rs.frame_data;
    world_frame.view_projection = Math::Mat4f::identity();
    world_frame.sample_count    = 1;
    world_frame.mip_bias        = 0.0f;
    const auto     frame_data   = Renderer::get_frame_allocator().allocate(&world_frame, sizeof(world_frame));
    const uint32_t pool_size[2] = {state.across, state.down};

    builder.read_storage_buffer(draws.instances);
    builder.read_storage_buffer(draws.pages);
    builder.read_buffer(draws.args);
    builder.read_storage_buffer(dirty);
    builder.read_storage_buffer(counts);
    builder.read_storage_buffer(maps);
    builder.read_storage_buffer(pages);
    builder.write_depth_stencil(state.pool_handle, {GRILoadAction::Load, GRIStoreAction::Store, 1.0f});
    builder.add_pass("ShadowPageDraw", RGPassType::Graphics,
                     [&vs, &state, &pipelines, draws, batches = std::move(batches), frame_data, pool_size, dirty,
                      counts, maps, pages](const RGResources& resources, GRICommandList& cmd)
                     {
                         const uint32_t width  = pool_size[0] * k_vsm_page_texels;
                         const uint32_t height = pool_size[1] * k_vsm_page_texels;
                         cmd.set_viewport(0, 0, width, height);
                         {
                             ShaderBinder binder(cmd, *pipelines.clear->get_pipeline_entry());
                             bind_uniform(binder, "g_clear", pool_size, sizeof(pool_size));
                             binder.storage_buffer("g_dirty", resources.get(dirty));
                             binder.storage_buffer("g_counts", resources.get(counts));
                             cmd.set_depth_bias(0.0f, 0.0f, false);
                             cmd.draw_primitives(state.page_count * 6, 0);
                         }
                         if (!bind_scene_geometry(cmd))
                         {
                             return;
                         }
                         const PipelineEntry*   current = nullptr;
                         Optional<ShaderBinder> binder;
                         for (uint32_t g = 0; g < batches.size(); ++g)
                         {
                             const auto& [pipeline, mirrored] = batches[g];
                             if (!pipeline)
                             {
                                 continue;
                             }
                             if (pipeline != current)
                             {
                                 current = pipeline;
                                 binder.emplace(cmd, *current);
                                 binder->uniform_buffer("g_frame", frame_data.buffer, frame_data.offset);
                                 bind_instances(vs, *binder);
                                 binder->storage_buffer("g_visible_indices", resources.get(draws.instances));
                                 binder->storage_buffer("g_visible_page", resources.get(draws.pages));
                                 binder->storage_buffer("g_page_maps", resources.get(maps));
                                 binder->storage_buffer("g_page_list", resources.get(pages));
                                 bind_uniform(*binder, "g_page_pool", pool_size, sizeof(pool_size));
                             }
                             cmd.set_front_face(mirrored);
                             cmd.set_depth_bias(1.0f, 1.5f, false);
                             cmd.draw_indexed_primitives_indirect(
                                 resources.get(draws.args), g * static_cast<uint32_t>(sizeof(DrawIndexedArguments)));
                         }
                     });

    builder.read_storage_buffer(dirty);
    builder.read_storage_buffer(counts);
    builder.write_storage_buffer(pages);
    builder.add_compute_pass(
        "ShadowPagesDone",
        [&pipelines, pages, counts, dirty, count = state.page_count](const RGResources& resources, GRICommandList& cmd)
        {
            ShaderBinder binder(cmd, *pipelines.clean);
            binder.storage_buffer("g_pages", resources.get(pages));
            binder.storage_buffer("g_counts", resources.get(counts));
            binder.storage_buffer("g_dirty", resources.get(dirty));
            cmd.dispatch((count + 63u) / 64u, 1, 1);
        });
}

RGTextureHandle add_shadow_page_debug_pass(RecordContext& context, const VirtualShadowState& state,
                                           const ComputePipelineEntry& pipeline, RGTextureHandle depth,
                                           RGTextureHandle color)
{
    ViewState&         vs      = context.view.state();
    const RenderScene& rs      = context.scene;
    RGBuilder&         builder = context.builder;

    DebugConstants debug{};
    debug.inverse_view_projection = inverse_view_projection_at_camera(rs.camera, vs.jitter);
    debug.size[0]                 = vs.width;
    debug.size[1]                 = vs.height;
    debug.pixel_size              = 2.0f / (rs.camera.projection.m[5] * static_cast<float>(vs.height));
    debug.sun_levels              = state.maps.sun_levels();
    debug.frame                   = state.frame;

    const RGTextureHandle out =
        builder.create_texture("shadow_page_debug", {vs.width, vs.height, GRIPixelFormat::RGBA16Float, 1, 1, true});
    const RGBufferHandle   maps = state.maps_handle, header = state.header_handle;
    const RGBufferHandle   table = state.table_handle, pages = state.pages_handle;
    const LightingHandles* lighting = context.blackboard.find<LightingHandles>();
    const RGBufferHandle   clusters = lighting ? lighting->clusters : RGBufferHandle{};

    builder.read_storage_texture(depth);
    builder.read_storage_texture(color);
    for (const RGBufferHandle buffer : {maps, header, table, pages})
    {
        builder.read_storage_buffer(buffer);
    }
    if (clusters.is_valid())
    {
        builder.read_storage_buffer(clusters);
    }
    builder.write_storage_texture(out);
    builder.add_compute_pass("ShadowPageDebug",
                             [&vs, &pipeline, debug, depth, color, maps, header, table, pages, clusters,
                              out](const RGResources& resources, GRICommandList& cmd)
                             {
                                 ShaderBinder binder(cmd, pipeline);
                                 bind_uniform(binder, "g_debug", &debug, sizeof(debug));
                                 bind_lights(binder, vs.lights, clusters.is_valid() ? resources.get(clusters) : nullptr,
                                             &vs.shadow_views);
                                 binder.uniform_buffer("g_frame", vs.frame.buffer, vs.frame.offset);
                                 binder.storage_texture("g_depth", resources.get(depth));
                                 binder.storage_texture("g_color", resources.get(color));
                                 binder.storage_buffer("g_maps", resources.get(maps));
                                 binder.storage_buffer("g_header", resources.get(header));
                                 binder.storage_buffer("g_table", resources.get(table));
                                 binder.storage_buffer("g_pages", resources.get(pages));
                                 binder.storage_texture("g_out", resources.get(out));
                                 cmd.dispatch((debug.size[0] + 7u) / 8u, (debug.size[1] + 7u) / 8u, 1);
                             });
    return out;
}

} // namespace Ignis

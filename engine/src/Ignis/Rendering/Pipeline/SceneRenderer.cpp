#include "igpch.h"
#include "SceneRenderer.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Resources/RenderTexture2D.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"
#include "Ignis/Rendering/Resources/StaticGeometryBatcher.h"

#include <numeric>

namespace Ignis
{

void SceneRenderer::ensure_gpu_buffers()
{
    if (!frame_buffers().entity_data)
    {
        GRIBufferDesc d;
        d.size                      = k_max_instances * static_cast<uint32_t>(sizeof(GPUInstanceData));
        d.usage                     = static_cast<GRIBufferUsage>(static_cast<uint32_t>(GRIBufferUsage::VertexBuffer) |
                                                                  static_cast<uint32_t>(GRIBufferUsage::Dynamic));
        frame_buffers().entity_data = RenderSystem::get_gri()->create_buffer(d);
    }
    if (!frame_buffers().cull_input)
    {
        GRIBufferDesc d;
        d.size                     = k_max_instances * static_cast<uint32_t>(sizeof(GPUCullInstance));
        d.usage                    = GRIBufferUsage::StorageBuffer;
        frame_buffers().cull_input = RenderSystem::get_gri()->create_buffer(d);
    }
    if (!frame_buffers().visible_indices)
    {
        GRIBufferDesc d;
        d.size  = k_max_view_instances * static_cast<uint32_t>(sizeof(uint32_t));
        d.usage = static_cast<GRIBufferUsage>(static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) |
                                              static_cast<uint32_t>(GRIBufferUsage::Dynamic));
        frame_buffers().visible_indices = RenderSystem::get_gri()->create_buffer(d);
    }
    if (!frame_buffers().gpu_cull_visible)
    {
        GRIBufferDesc d;
        d.size  = k_max_instances * 2u * static_cast<uint32_t>(sizeof(uint32_t));
        d.usage = static_cast<GRIBufferUsage>(static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) |
                                              static_cast<uint32_t>(GRIBufferUsage::Dynamic));
        frame_buffers().gpu_cull_visible = RenderSystem::get_gri()->create_buffer(d);
    }
    if (!frame_buffers().atomic_counter)
    {
        GRIBufferDesc d;
        d.size  = static_cast<uint32_t>(sizeof(uint32_t));
        d.usage = static_cast<GRIBufferUsage>(static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) |
                                              static_cast<uint32_t>(GRIBufferUsage::Dynamic));
        frame_buffers().atomic_counter = RenderSystem::get_gri()->create_buffer(d);
    }
    if (!frame_buffers().draw_args)
    {
        GRIBufferDesc d;
        d.size                    = k_max_view_batches * static_cast<uint32_t>(sizeof(DrawIndexedArguments));
        d.usage                   = static_cast<GRIBufferUsage>(static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) |
                                                                static_cast<uint32_t>(GRIBufferUsage::IndirectBuffer) |
                                                                static_cast<uint32_t>(GRIBufferUsage::Dynamic));
        frame_buffers().draw_args = RenderSystem::get_gri()->create_buffer(d);
    }
    if (!frame_buffers().cull_constants)
    {
        GRIBufferDesc d;
        d.size  = static_cast<uint32_t>(sizeof(GPUCullConstants));
        d.usage = static_cast<GRIBufferUsage>(static_cast<uint32_t>(GRIBufferUsage::UniformBuffer) |
                                              static_cast<uint32_t>(GRIBufferUsage::Dynamic));
        frame_buffers().cull_constants = RenderSystem::get_gri()->create_buffer(d);
    }
}

void SceneRenderer::build_commands(const RenderScene& rs)
{
    m_depth_batches.clear();
    m_fwd_batches.clear();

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

        GRIPipelineState* depth_pso = mat->get_depth_pso();

        const bool merge = !m_depth_batches.empty() && m_depth_batches.back().pso_id == proxy.depth_pso_id &&
                           m_depth_batches.back().buffer_id == proxy.buffer_id &&
                           m_depth_batches.back().args.first_index == proxy.slot.first_index &&
                           m_depth_batches.back().mirrored == proxy.mirrored;
        if (!merge)
        {
            DrawBatch batch;
            batch.args.index_count    = proxy.slot.index_count;
            batch.args.instance_count = 0;
            batch.args.first_index    = proxy.slot.first_index;
            batch.args.base_vertex    = proxy.slot.base_vertex;
            batch.args.base_instance  = total_visible;
            batch.mesh                = nullptr; // global batcher mesh — resolved at draw time
            batch.pso                 = depth_pso;
            batch.material            = mat->is_masked() ? mat.get() : nullptr;
            batch.buffer_id           = proxy.buffer_id;
            batch.mirrored            = proxy.mirrored;
            batch.pso_id              = proxy.depth_pso_id;
            batch.material_id         = 0;
            m_depth_batches.push_back(batch);
        }
        m_depth_batches.back().args.instance_count++;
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
        const bool merge =
            !transparent && !m_fwd_batches.empty() && m_fwd_batches.back().buffer_id == proxy.buffer_id &&
            m_fwd_batches.back().args.first_index == proxy.slot.first_index &&
            m_fwd_batches.back().mirrored == proxy.mirrored && m_fwd_batches.back().pso_id == proxy.material_id &&
            m_fwd_batches.back().material_id == proxy.material_id;
        if (!merge)
        {
            DrawBatch batch;
            batch.args.index_count    = proxy.slot.index_count;
            batch.args.instance_count = 0;
            batch.args.first_index    = proxy.slot.first_index;
            batch.args.base_vertex    = proxy.slot.base_vertex;
            batch.args.base_instance  = total_visible;
            batch.mesh                = nullptr;
            batch.pso                 = mat->get_pipeline_state();
            batch.material            = mat.get();
            batch.buffer_id           = proxy.buffer_id;
            batch.mirrored            = proxy.mirrored;
            batch.pso_id              = proxy.material_id;
            batch.material_id         = proxy.material_id;
            m_fwd_batches.push_back(batch);
        }
        m_fwd_batches.back().args.instance_count++;
        cpu_visible_indices.push_back(proxy.entity_index);
        total_visible++;
    }

    build_shadow_commands(rs, cpu_visible_indices);

    if (cpu_visible_indices.empty())
    {
        return;
    }

    IG_CORE_ASSERT(frame_buffers().visible_indices && frame_buffers().draw_args,
                   "SceneRenderer: GPU buffers not allocated");

    RenderSystem::get_gri()->update_buffer(frame_buffers().visible_indices.get(), cpu_visible_indices.data(),
                                           static_cast<uint32_t>(cpu_visible_indices.size() * sizeof(uint32_t)));

    const uint32_t total_batches =
        static_cast<uint32_t>(m_depth_batches.size() + m_fwd_batches.size() + m_shadow_batches.size());
    IG_CORE_ASSERT(total_batches <= k_max_view_batches, "SceneRenderer: k_max_batches exceeded");

    Vector<DrawIndexedArguments> all_args;
    all_args.reserve(total_batches);
    for (const DrawBatch& b : m_depth_batches)
    {
        all_args.push_back(b.args);
    }
    for (const DrawBatch& b : m_fwd_batches)
    {
        all_args.push_back(b.args);
    }
    for (const DrawBatch& b : m_shadow_batches)
    {
        all_args.push_back(b.args);
    }

    RenderSystem::get_gri()->update_buffer(frame_buffers().draw_args.get(), all_args.data(),
                                           static_cast<uint32_t>(total_batches * sizeof(DrawIndexedArguments)));
}

void SceneRenderer::build_shadow_commands(const RenderScene& rs, Vector<uint32_t>& visible_indices)
{
    RenderResourceCache& cache = Renderer::get_resource_cache();
    for (ShadowDraw& draw : m_shadow_draws)
    {
        draw.first_batch = static_cast<uint32_t>(m_shadow_batches.size());
        for (const DrawProxy& proxy : rs.caster_proxies)
        {
            const CullProxy& bounds = rs.cull_proxies[proxy.entity_index];
            if (!casts_into(draw.view, bounds.world_center, bounds.world_radius))
            {
                continue;
            }
            if (visible_indices.size() >= k_max_view_instances || m_shadow_batches.size() >= k_max_view_batches / 2)
            {
                IG_CORE_WARN("SceneRenderer: too many shadow casters, some shadows are missing");
                break;
            }
            SharedPtr<Material> mat = cache.find_material(proxy.mat_key);
            if (!mat || !mat->get_shadow_pso())
            {
                continue;
            }

            const bool merge = m_shadow_batches.size() > draw.first_batch &&
                               m_shadow_batches.back().pso_id == proxy.depth_pso_id &&
                               m_shadow_batches.back().buffer_id == proxy.buffer_id &&
                               m_shadow_batches.back().args.first_index == proxy.slot.first_index &&
                               m_shadow_batches.back().mirrored == proxy.mirrored;
            if (!merge)
            {
                DrawBatch batch{};
                batch.args.index_count   = proxy.slot.index_count;
                batch.args.first_index   = proxy.slot.first_index;
                batch.args.base_vertex   = proxy.slot.base_vertex;
                batch.args.base_instance = static_cast<uint32_t>(visible_indices.size());
                batch.pso                = mat->get_shadow_pso();
                batch.material           = mat->is_masked() ? mat.get() : nullptr;
                batch.buffer_id          = proxy.buffer_id;
                batch.mirrored           = proxy.mirrored;
                batch.pso_id             = proxy.depth_pso_id;
                m_shadow_batches.push_back(batch);
            }
            m_shadow_batches.back().args.instance_count++;
            visible_indices.push_back(proxy.entity_index);
        }
        draw.batch_count = static_cast<uint32_t>(m_shadow_batches.size()) - draw.first_batch;
    }
}

void SceneRenderer::add_shadow_pass(RGBuilder& builder, RGTextureHandle atlas, bool cascade, RGBufferHandle indices,
                                    RGBufferHandle args)
{
    if (indices.is_valid())
    {
        builder.read_storage_buffer(indices);
    }
    if (args.is_valid())
    {
        builder.read_buffer(args);
    }
    builder.write_depth_stencil(atlas, {GRILoadAction::Clear, GRIStoreAction::Store, 1.0f});
    builder.add_pass(cascade ? "ShadowCascades" : "ShadowLocal", RGPassType::Graphics,
                     [this, cascade](GRICommandList& cmd)
                     {
                         GRIBuffer* global_vb = StaticGeometryBatcher::get().get_global_vb();
                         GRIBuffer* global_ib = StaticGeometryBatcher::get().get_global_ib();
                         if (!global_vb || !global_ib || m_shadow_batches.empty())
                         {
                             return;
                         }
                         cmd.set_vertex_buffer(frame_buffers().entity_data.get(), 0, k_entity_buffer_slot);
                         cmd.set_vertex_buffer(frame_buffers().visible_indices.get(), 0, k_instance_buffer_slot);
                         cmd.set_vertex_buffer(global_vb);
                         cmd.set_index_buffer(global_ib, GRIIndexFormat::Uint32);

                         const uint32_t offset = static_cast<uint32_t>(m_depth_batches.size() + m_fwd_batches.size());
                         for (const ShadowDraw& draw : m_shadow_draws)
                         {
                             if (draw.view.cascade != cascade)
                             {
                                 continue;
                             }
                             cmd.set_viewport(draw.view.x, draw.view.y, draw.view.size, draw.view.size);
                             for (const GRIShaderStage stage : {GRIShaderStage::Vertex, GRIShaderStage::Pixel})
                             {
                                 cmd.set_uniform_buffer(draw.frame.buffer,
                                                        static_cast<uint32_t>(DefaultBindings::FrameData), stage,
                                                        draw.frame.offset);
                             }
                             for (uint32_t i = draw.first_batch; i < draw.first_batch + draw.batch_count; ++i)
                             {
                                 const DrawBatch& batch = m_shadow_batches[i];
                                 cmd.set_graphics_pipeline_state(batch.pso);
                                 cmd.set_front_face(batch.mirrored);
                                 cmd.set_depth_bias(1.0f, 1.5f, cascade);
                                 if (batch.material)
                                 {
                                     cmd.set_uniform_buffer(batch.material->get_params_buffer(),
                                                            static_cast<uint32_t>(DefaultBindings::MaterialArgs),
                                                            GRIShaderStage::Pixel);
                                 }
                                 cmd.draw_indexed_primitives_indirect(
                                     frame_buffers().draw_args.get(),
                                     (offset + i) * static_cast<uint32_t>(sizeof(DrawIndexedArguments)));
                             }
                         }
                     });
}

void SceneRenderer::resize(uint32_t w, uint32_t h)
{
    if (w == 0 || h == 0 || (w == m_rt_width && h == m_rt_height))
    {
        return;
    }

    m_rt_width  = w;
    m_rt_height = h;

    m_samples = Renderer::get_config().msaa_samples;

    GRITexture2DDesc color_desc;
    color_desc.sample_count   = m_samples;
    color_desc.width          = w;
    color_desc.height         = h;
    color_desc.num_mip_levels = 1;
    color_desc.format         = GRIPixelFormat::RGBA16Float;
    m_color_rt                = RenderSystem::get_gri()->create_texture2d(color_desc);

    GRITexture2DDesc ldr_desc;
    ldr_desc.width          = w;
    ldr_desc.height         = h;
    ldr_desc.num_mip_levels = 1;
    ldr_desc.format         = GRIPixelFormat::BGRA8Unorm;
    m_ldr_rt                = RenderSystem::get_gri()->create_texture2d(ldr_desc);

    GRITexture2DDesc depth_desc;
    depth_desc.width          = w;
    depth_desc.height         = h;
    depth_desc.num_mip_levels = 1;
    depth_desc.format         = GRIPixelFormat::Depth32Float;
    m_resolved_depth_rt       = m_samples > 1 ? RenderSystem::get_gri()->create_texture2d(depth_desc) : nullptr;
    depth_desc.sample_count   = m_samples;
    m_depth_rt                = RenderSystem::get_gri()->create_texture2d(depth_desc);
}

SceneRenderHandles SceneRenderer::render_scene(const RenderScene& rs, RGBuilder& builder)
{
    IG_ASSERT(m_color_rt && m_depth_rt && m_ldr_rt,
              "SceneRenderer: RTs not initialized — call resize() before render_scene()");

    GPUFrameData fd = rs.frame_data;
    fd.debug_mode   = m_debug_mode;
    m_exposure      = fd.exposure;
    fd.sample_count = m_samples;
    m_frame_index   = Renderer::get_frame_allocator().get_frame_index();

    m_shadow_batches.clear();
    m_shadow_draws.clear();
    for (const ShadowView& view : build_shadow_views(rs.camera, rs.shadow_distance, fd))
    {
        m_shadow_draws.push_back({view, {}, 0, 0});
    }
    Renderer::upload_frame_data(fd);
    for (ShadowDraw& draw : m_shadow_draws)
    {
        GPUFrameData light_frame    = fd;
        light_frame.view_projection = draw.view.view_projection;
        light_frame.sample_count    = 1;
        draw.frame                  = Renderer::get_frame_allocator().allocate(&light_frame, sizeof(light_frame));
    }

    // Upload instance data and cull proxies to persistent GPU buffers.
    const uint32_t entity_count = static_cast<uint32_t>(rs.instance_data.size());
    if (entity_count > 0)
    {
        ensure_gpu_buffers();
        IG_CORE_ASSERT(entity_count <= k_max_instances, "SceneRenderer: entity_count exceeds k_max_instances");

        for (uint32_t i = 0; i < entity_count; ++i)
        {
            RenderSystem::get_gri()->update_buffer(frame_buffers().entity_data.get(), &rs.instance_data[i],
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
            RenderSystem::get_gri()->update_buffer(frame_buffers().cull_input.get(), &ci,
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
        RenderSystem::get_gri()->update_buffer(frame_buffers().cull_constants.get(), &cc, sizeof(GPUCullConstants));

        const uint32_t zero = 0;
        RenderSystem::get_gri()->update_buffer(frame_buffers().atomic_counter.get(), &zero, sizeof(uint32_t));
    }

    build_commands(rs);

    RGTextureHandle color = builder.import_texture("scene_color", m_color_rt.get());
    RGTextureHandle depth = builder.import_texture("scene_depth", m_depth_rt.get());

    const bool has_draws = (!m_depth_batches.empty() || !m_fwd_batches.empty()) && frame_buffers().entity_data &&
                           frame_buffers().draw_args && frame_buffers().visible_indices;

    constexpr GRIBufferUsage k_storage_dynamic = static_cast<GRIBufferUsage>(
        static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) | static_cast<uint32_t>(GRIBufferUsage::Dynamic));
    constexpr GRIBufferUsage k_indirect_dynamic = static_cast<GRIBufferUsage>(
        static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) | static_cast<uint32_t>(GRIBufferUsage::IndirectBuffer) |
        static_cast<uint32_t>(GRIBufferUsage::Dynamic));

    RGBufferHandle vis_h =
        has_draws ? builder.import_buffer("vis_indices", frame_buffers().visible_indices.get(), k_storage_dynamic)
                  : RGBufferHandle{};
    RGBufferHandle draw_args_h =
        has_draws ? builder.import_buffer("draw_args", frame_buffers().draw_args.get(), k_indirect_dynamic)
                  : RGBufferHandle{};

    GRIComputePipelineStatePtr cull_pso = Renderer::get_global_cache().get_cull_pipeline_state();

    RGBufferHandle gpu_vis_h;
    if (cull_pso && entity_count > 0 && frame_buffers().cull_input && frame_buffers().gpu_cull_visible)
    {
        RGBufferHandle cull_input_h =
            builder.import_buffer("cull_input", frame_buffers().cull_input.get(), GRIBufferUsage::StorageBuffer);
        RGBufferHandle counter_h =
            builder.import_buffer("cull_counter", frame_buffers().atomic_counter.get(), k_storage_dynamic);
        gpu_vis_h = builder.import_buffer("gpu_cull_vis", frame_buffers().gpu_cull_visible.get(), k_storage_dynamic);

        builder.read_storage_buffer(cull_input_h);
        builder.write_storage_buffer(gpu_vis_h);
        builder.write_storage_buffer(counter_h);
        builder.add_compute_pass("GPUCull",
                                 [this, cull_pso, entity_count](GRICommandList& cmd)
                                 {
                                     cmd.set_compute_pipeline_state(cull_pso.get());
                                     cmd.set_uniform_buffer(frame_buffers().cull_constants.get(), 4,
                                                            GRIShaderStage::Compute);
                                     cmd.set_storage_buffer(frame_buffers().cull_input.get(), 5);
                                     cmd.set_storage_buffer(frame_buffers().gpu_cull_visible.get(), 6);
                                     cmd.set_storage_buffer(frame_buffers().atomic_counter.get(), 7);
                                     cmd.dispatch((entity_count + 63u) / 64u, 1, 1);
                                 });
    }

    // --- Shadow atlases ---
    RGTextureHandle atlases[2];
    for (const bool cascade : {true, false})
    {
        const bool needed = has_draws && std::any_of(m_shadow_draws.begin(), m_shadow_draws.end(),
                                                     [&](const ShadowDraw& d) { return d.view.cascade == cascade; });
        if (!needed)
        {
            continue;
        }
        GRITexture2DPtr& atlas = cascade ? m_cascade_atlas : m_local_atlas;
        if (!atlas)
        {
            GRITexture2DDesc desc;
            desc.width  = k_shadow_atlas;
            desc.height = k_shadow_atlas;
            desc.format = GRIPixelFormat::Depth32Float;
            atlas       = RenderSystem::get_gri()->create_texture2d(desc);
        }
        atlases[cascade] = builder.import_texture(cascade ? "shadow_cascades" : "shadow_local", atlas.get());
        add_shadow_pass(builder, atlases[cascade], cascade, vis_h, draw_args_h);
    }

    // --- Depth pre-pass ---
    if (gpu_vis_h.is_valid())
    {
        builder.read_storage_buffer(gpu_vis_h);
    }
    if (vis_h.is_valid())
    {
        builder.read_storage_buffer(vis_h);
    }
    if (draw_args_h.is_valid())
    {
        builder.read_buffer(draw_args_h);
    }
    builder.write_depth_stencil(depth, {GRILoadAction::Clear, GRIStoreAction::Store, k_far_depth});
    builder.add_pass(
        "DepthPrePass", RGPassType::Graphics,
        [this](GRICommandList& cmd)
        {
            if (m_depth_batches.empty() || !frame_buffers().entity_data || !frame_buffers().visible_indices)
            {
                return;
            }
            Renderer::bind_frame_data(cmd);
            cmd.set_vertex_buffer(frame_buffers().entity_data.get(), 0, k_entity_buffer_slot);
            cmd.set_vertex_buffer(frame_buffers().visible_indices.get(), 0, k_instance_buffer_slot);

            GRIPipelineState* current_pso = nullptr;
            GRIBuffer*        global_vb   = StaticGeometryBatcher::get().get_global_vb();
            GRIBuffer*        global_ib   = StaticGeometryBatcher::get().get_global_ib();
            if (!global_vb || !global_ib)
            {
                return;
            }
            cmd.set_vertex_buffer(global_vb);
            cmd.set_index_buffer(global_ib, GRIIndexFormat::Uint32);
            for (uint32_t i = 0; i < static_cast<uint32_t>(m_depth_batches.size()); ++i)
            {
                const DrawBatch& batch = m_depth_batches[i];
                if (batch.pso != current_pso)
                {
                    cmd.set_graphics_pipeline_state(batch.pso);
                    current_pso = batch.pso;
                }
                cmd.set_front_face(batch.mirrored);
                if (batch.material)
                {
                    cmd.set_uniform_buffer(batch.material->get_params_buffer(),
                                           static_cast<uint32_t>(DefaultBindings::MaterialArgs), GRIShaderStage::Pixel);
                }
                cmd.draw_indexed_primitives_indirect(frame_buffers().draw_args.get(),
                                                     i * static_cast<uint32_t>(sizeof(DrawIndexedArguments)));
            }
        });

    builder.read_texture(depth);
    for (const RGTextureHandle atlas : atlases)
    {
        if (atlas.is_valid())
        {
            builder.read_texture(atlas);
        }
    }

    // --- Forward scene pass ---
    if (vis_h.is_valid())
    {
        builder.read_storage_buffer(vis_h);
    }
    if (draw_args_h.is_valid())
    {
        builder.read_buffer(draw_args_h);
    }
    builder.write_render_target(0, color, RGColorAttachmentDesc::clear({0.0f, 0.0f, 0.0f, 1.0f}));
    builder.write_depth_stencil(depth, {GRILoadAction::Load, GRIStoreAction::Store, k_far_depth});
    const bool            draw_sky = rs.has_sky && m_debug_mode == 0;
    const EnvironmentMaps environment =
        rs.has_sky ? Renderer::get_global_cache().get_scene_environment() : EnvironmentMaps{};
    builder.add_pass("ForwardScene", RGPassType::Graphics,
                     [this, draw_sky, environment, sky_camera = rs.sky_camera, cascades = atlases[1].is_valid(),
                      local = atlases[0].is_valid()](GRICommandList& cmd)
                     {
                         if (draw_sky)
                         {
                             Renderer::draw_sky(cmd, Renderer::get_frame_allocator(), environment, sky_camera, false);
                         }
                         if (m_fwd_batches.empty() || !frame_buffers().entity_data || !frame_buffers().visible_indices)
                         {
                             return;
                         }
                         Renderer::bind_frame_data(cmd);

                         Renderer::bind_ibl(cmd, environment);
                         if (cascades)
                         {
                             cmd.set_texture(m_cascade_atlas.get(), 3, GRIShaderStage::Pixel);
                         }
                         if (local)
                         {
                             cmd.set_texture(m_local_atlas.get(), 4, GRIShaderStage::Pixel);
                         }

                         cmd.set_vertex_buffer(frame_buffers().entity_data.get(), 0, k_entity_buffer_slot);
                         cmd.set_vertex_buffer(frame_buffers().visible_indices.get(), 0, k_instance_buffer_slot);

                         GRIPipelineState* current_pso = nullptr;
                         const Material*   current_mat = nullptr;
                         GRIBuffer*        global_vb   = StaticGeometryBatcher::get().get_global_vb();
                         GRIBuffer*        global_ib   = StaticGeometryBatcher::get().get_global_ib();
                         if (!global_vb || !global_ib)
                         {
                             return;
                         }
                         cmd.set_vertex_buffer(global_vb);
                         cmd.set_index_buffer(global_ib, GRIIndexFormat::Uint32);
                         const uint32_t depth_count = static_cast<uint32_t>(m_depth_batches.size());
                         for (uint32_t i = 0; i < static_cast<uint32_t>(m_fwd_batches.size()); ++i)
                         {
                             const DrawBatch& batch = m_fwd_batches[i];
                             if (batch.pso != current_pso)
                             {
                                 cmd.set_graphics_pipeline_state(batch.pso);
                                 current_pso = batch.pso;
                             }
                             cmd.set_front_face(batch.mirrored);
                             if (batch.material != current_mat)
                             {
                                 GRIBuffer* params = batch.material->get_params_buffer()
                                                         ? batch.material->get_params_buffer()
                                                         : Renderer::get_default_material_params();
                                 cmd.set_uniform_buffer(params, static_cast<uint32_t>(DefaultBindings::MaterialArgs),
                                                        GRIShaderStage::Pixel);
                                 current_mat = batch.material;
                             }
                             cmd.draw_indexed_primitives_indirect(
                                 frame_buffers().draw_args.get(),
                                 (depth_count + i) * static_cast<uint32_t>(sizeof(DrawIndexedArguments)));
                         }
                     });

    return {color, depth};
}

SceneRenderHandles SceneRenderer::render_tonemap(const SceneRenderHandles& scene, RGBuilder& builder)
{
    const GlobalEngineCache& gec    = Renderer::get_global_cache();
    SharedPtr<Material> tonemap_mat = m_debug_mode == 0 ? gec.get_tonemap_material() : gec.get_passthrough_material();
    RGTextureHandle     ldr         = builder.import_texture("scene_ldr", m_ldr_rt.get());
    RGTextureHandle     depth       = scene.depth;
    builder.read_texture(scene.color);
    if (m_resolved_depth_rt)
    {
        builder.read_texture(scene.depth);
        depth = builder.import_texture("scene_depth_resolved", m_resolved_depth_rt.get());
        builder.write_depth_stencil(depth, {GRILoadAction::DontCare, GRIStoreAction::Store, k_far_depth});
    }
    builder.write_render_target(0, ldr, RGColorAttachmentDesc::clear({0.0f, 0.0f, 0.0f, 1.0f}));
    builder.add_pass("Tonemap", RGPassType::Graphics,
                     [this, tonemap_mat](GRICommandList& cmd)
                     {
                         if (!tonemap_mat)
                         {
                             return;
                         }
                         cmd.set_graphics_pipeline_state(tonemap_mat->get_pipeline_state());
                         const float params[4] = {m_exposure, 0.0f, 0.0f, 0.0f};
                         const auto  uniforms  = Renderer::get_frame_allocator().allocate(params, sizeof(params));
                         cmd.set_uniform_buffer(uniforms.buffer, static_cast<uint32_t>(DefaultBindings::MaterialArgs),
                                                GRIShaderStage::Pixel, uniforms.offset);
                         cmd.set_texture(m_color_rt.get(), 0, GRIShaderStage::Pixel);
                         if (m_resolved_depth_rt)
                         {
                             cmd.set_texture(m_depth_rt.get(), 1, GRIShaderStage::Pixel);
                         }
                         cmd.draw_primitives(3);
                     });
    return {ldr, depth};
}

} // namespace Ignis

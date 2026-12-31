#include "igpch.h"
#include "CullPass.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

void add_cull_pass(ViewState& state, RGBuilder& builder, const DrawHandles& draws, uint32_t instance_count,
                   const Vector<CullView>& views)
{
    const SharedPtr<ComputePipelineEntry> cull = Renderer::get_global_cache().get_cull_pipeline();
    if (!cull || instance_count == 0 || views.empty() || !draws.args.is_valid())
    {
        return;
    }
    Vector<decltype(Renderer::get_frame_allocator().allocate(nullptr, 0))> uniforms;
    uniforms.reserve(views.size());
    for (const CullView& view : views)
    {
        GPUCullConstants constants{};
        std::copy_n(view.frustum.planes, 6, constants.planes);
        constants.instance_count = instance_count;
        constants.first_argument = view.first_argument;
        uniforms.push_back(Renderer::get_frame_allocator().allocate(&constants, sizeof(constants)));
    }

    builder.write_storage_buffer(draws.indices);
    builder.write_storage_buffer(draws.args);
    builder.add_compute_pass("GPUCull",
                             [&state, cull, uniforms = std::move(uniforms), draws,
                              instance_count](const RGResources& resources, GRICommandList& cmd)
                             {
                                 ShaderBinder binder(cmd, *cull);
                                 binder.storage_buffer("g_bounds", state.frame_buffers().bounds.get());
                                 binder.storage_buffer("g_instances", state.frame_buffers().entity_data.get());
                                 binder.storage_buffer("g_visible", resources.get(draws.indices));
                                 binder.storage_buffer("g_args", resources.get(draws.args));
                                 for (const auto& view : uniforms)
                                 {
                                     binder.uniform_buffer("g_cull", view.buffer, view.offset);
                                     cmd.dispatch((instance_count + 63u) / 64u, 1, 1);
                                 }
                             });
}

void add_paged_cull_pass(ViewState& state, RGBuilder& builder, const PagedCullPipelines& pipelines,
                         const PagedDraws& draws, uint32_t instance_count, uint32_t group_count, uint32_t capacity,
                         const Vector<PagedCullView>& views)
{
    struct Constants
    {
        Math::Vec4f planes[6];
        uint32_t    instance_count;
        uint32_t    map;
        uint32_t    group_count;
        uint32_t    capacity;
    };
    Vector<decltype(Renderer::get_frame_allocator().allocate(nullptr, 0))> uniforms;
    uniforms.reserve(views.size());
    for (const PagedCullView& view : views)
    {
        Constants constants{};
        std::copy_n(view.frustum.planes, 6, constants.planes);
        constants.instance_count = instance_count;
        constants.map            = view.map;
        constants.group_count    = group_count;
        constants.capacity       = capacity;
        uniforms.push_back(Renderer::get_frame_allocator().allocate(&constants, sizeof(constants)));
    }

    for (const RGBufferHandle buffer : {draws.instances, draws.pages, draws.args, draws.groups, draws.counts})
    {
        builder.write_storage_buffer(buffer);
    }
    for (const RGBufferHandle buffer : {draws.maps, draws.mask, draws.table})
    {
        builder.read_storage_buffer(buffer);
    }
    builder.add_compute_pass(
        "PageCull",
        [&state, pipelines, uniforms = std::move(uniforms), draws, instance_count,
         group_count](const RGResources& resources, GRICommandList& cmd)
        {
            const auto run = [&](const ComputePipelineEntry& pipeline, size_t view, uint32_t threads)
            {
                ShaderBinder binder(cmd, pipeline);
                binder.uniform_buffer("g_cull", uniforms[view].buffer, uniforms[view].offset);
                binder.storage_buffer("g_bounds", state.frame_buffers().bounds.get());
                binder.storage_buffer("g_instances", state.frame_buffers().entity_data.get());
                binder.storage_buffer("g_visible", resources.get(draws.instances));
                binder.storage_buffer("g_visible_page", resources.get(draws.pages));
                binder.storage_buffer("g_args", resources.get(draws.args));
                binder.storage_buffer("g_group", resources.get(draws.groups));
                binder.storage_buffer("g_counts", resources.get(draws.counts));
                binder.storage_buffer("g_maps", resources.get(draws.maps));
                binder.storage_buffer("g_mask", resources.get(draws.mask));
                binder.storage_buffer("g_table", resources.get(draws.table));
                cmd.dispatch((threads + 63u) / 64u, 1, 1);
            };
            const auto barrier = [&](RGBufferHandle handle)
            { cmd.memory_barrier(resources.get(handle), GRIAccessFlags::ComputeWrite, GRIAccessFlags::ComputeRead); };
            run(*pipelines.reset, 0, group_count * 2);
            barrier(draws.groups);
            for (size_t i = 0; i < uniforms.size(); ++i)
            {
                run(*pipelines.count, i, instance_count);
            }
            barrier(draws.groups);
            run(*pipelines.place, 0, 1);
            barrier(draws.args);
            for (size_t i = 0; i < uniforms.size(); ++i)
            {
                run(*pipelines.fill, i, instance_count);
            }
        });
}

} // namespace Ignis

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

} // namespace Ignis

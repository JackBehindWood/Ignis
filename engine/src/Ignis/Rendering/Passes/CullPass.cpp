#include "igpch.h"
#include "CullPass.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

RGBufferHandle add_cull_pass(SceneView& view, RGBuilder& builder, uint32_t entity_count)
{
    ViewState&               state             = view.state();
    constexpr GRIBufferUsage k_storage_dynamic = static_cast<GRIBufferUsage>(
        static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) | static_cast<uint32_t>(GRIBufferUsage::Dynamic));

    const SharedPtr<ComputePipelineEntry> cull = Renderer::get_global_cache().get_cull_pipeline();

    RGBufferHandle gpu_vis_h;
    if (cull && entity_count > 0 && state.frame_buffers().cull_input && state.frame_buffers().gpu_cull_visible)
    {
        RGBufferHandle cull_input_h =
            builder.import_buffer("cull_input", state.frame_buffers().cull_input.get(), GRIBufferUsage::StorageBuffer);
        const RGBufferHandle counter_h =
            builder.import_buffer("cull_counter", state.frame_buffers().atomic_counter.get(), k_storage_dynamic);
        gpu_vis_h =
            builder.import_buffer("gpu_cull_vis", state.frame_buffers().gpu_cull_visible.get(), k_storage_dynamic);

        builder.read_storage_buffer(cull_input_h);
        builder.write_storage_buffer(gpu_vis_h);
        builder.write_storage_buffer(counter_h);
        builder.add_compute_pass(
            "GPUCull",
            [&state, cull, entity_count, gpu_vis_h, counter_h](const RGResources& resources, GRICommandList& cmd)
            {
                ShaderBinder binder(cmd, *cull);
                binder.uniform_buffer("g_cull", state.frame_buffers().cull_constants.get());
                binder.storage_buffer("g_input", state.frame_buffers().cull_input.get());
                binder.storage_buffer("g_visible", resources.get(gpu_vis_h));
                binder.storage_buffer("g_counter", resources.get(counter_h));
                cmd.dispatch((entity_count + 63u) / 64u, 1, 1);
            });
    }
    return gpu_vis_h;
}

} // namespace Ignis

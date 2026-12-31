#include "Ignis/Rendering/RenderGraph/RGBindingSet.h"
#include "igpch.h"
#include "PassCommon.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"
#include "Ignis/Rendering/Resources/StaticGeometryBatcher.h"

namespace Ignis
{

void bind_set(ShaderBinder& binder, const RGResources& resources, const RGBindingSet& set)
{
    for (const RGBinding& binding : set)
    {
        if (binding.constants)
        {
            binder.uniform_buffer(binding.name, binding.constants, binding.offset);
        }
        else if (GRITexture2D* texture = resources.try_get(binding.texture))
        {
            binder.texture(binding.name, texture);
        }
        else if (binding.buffer.is_valid())
        {
            binder.storage_buffer(binding.name, resources.get(binding.buffer));
        }
    }
}

void bind_view_frame(const ViewState& state, ShaderBinder& binder)
{
    binder.uniform_buffer("g_frame", state.frame.buffer, state.frame.offset);
}

void bind_instances(ViewState& state, ShaderBinder& binder)
{
    binder.storage_buffer("g_instances", state.frame_buffers().entity_data.get());
    binder.storage_buffer("g_materials", state.frame_buffers().materials.get());
    binder.storage_buffer("g_visible_indices", state.frame_buffers().visible_indices.get());
}

bool bind_scene_geometry(GRICommandList& cmd)
{
    GRIBuffer* global_vb = StaticGeometryBatcher::get().get_global_vb();
    GRIBuffer* global_ib = StaticGeometryBatcher::get().get_global_ib();
    if (!global_vb || !global_ib)
    {
        return false;
    }
    cmd.set_vertex_buffer(global_vb);
    cmd.set_index_buffer(global_ib, GRIIndexFormat::Uint32);
    return true;
}

void read_draws(RGBuilder& builder, const DrawHandles& draws)
{
    if (draws.indices.is_valid())
    {
        builder.read_storage_buffer(draws.indices);
    }
    if (draws.args.is_valid())
    {
        builder.read_buffer(draws.args);
    }
}

} // namespace Ignis

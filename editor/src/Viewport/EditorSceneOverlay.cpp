#include "edpch.h"
#include "Viewport/EditorSceneOverlay.h"
#include "EditorResourceCache.h"

#include <Ignis/Rendering/Core/ShaderBinder.h>
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Rendering/Core/Renderer.h>
#include <Ignis/Rendering/Core/RenderSystem.h>
#include <Ignis/Rendering/Resources/RenderMesh.h>
#include <Ignis/Rendering/RenderGraph/RGBuilder.h>
#include <Ignis/Rendering/Shaders/ShaderCache.h>
#include <Ignis/Rendering/Resources/StaticGeometryBatcher.h>
#include <Ignis/Rendering/GRI/GRICommandList.h>
#include <Ignis/Rendering/Pipeline/RenderScene.h>
#include <Ignis/Scene/MaterialResolver.h>
#include <Ignis/Rendering/Pipeline/SceneView.h>

namespace Ignis
{

void EditorSceneOverlay::resize(uint32_t w, uint32_t h, float pixel_scale)
{
    m_pixel_scale = pixel_scale;
    if (w == 0 || h == 0 || (w == m_width && h == m_height))
    {
        return;
    }
    m_width  = w;
    m_height = h;

    GRITexture2DDesc desc;
    desc.width          = w;
    desc.height         = h;
    desc.num_mip_levels = 1;
    desc.format         = GRIPixelFormat::RGBA8Unorm;
    m_sel_mask_rt       = RenderSystem::get_gri()->create_texture2d(desc);
}

SharedPtr<Material> EditorSceneOverlay::selection_material(bool masked, GRICullMode cull)
{
    SelectionShaders& shaders = m_sel_shaders[masked];
    if (!shaders.vs || !shaders.ps)
    {
        ShaderCompilerOptions opts;
        opts.defines      = {{"IG_MASKED", masked ? "1" : "0"}};
        const Path source = Renderer::get_config().engine_shaders / "geometry" / "selection_mask.hlsl";
        shaders.vs        = ShaderCache::get().get_or_compile(source, GRIShaderStage::Vertex, opts);
        shaders.ps        = ShaderCache::get().get_or_compile(source, GRIShaderStage::Pixel, opts);
    }
    if (!shaders.vs || !shaders.ps)
    {
        return nullptr;
    }

    GRIDepthStencilDesc ds;
    ds.depth_write = false;
    GRIRasterDesc raster;
    raster.cull_mode = cull;
    return Renderer::get_material_factory().get_or_create(
        shaders.vs, shaders.ps, "standard_mesh",
        RenderTargetLayout::single(GRIPixelFormat::RGBA8Unorm, Renderer::get_config().depth_format), ds, raster, {});
}

void EditorSceneOverlay::draw_grid(const SceneView& view, RGTextureHandle color, RGTextureHandle depth,
                                   RGBuilder& builder)
{
    Material* grid_mat = EditorResourceCache::get().get_material(EditorMaterial::Grid).get();
    if (!grid_mat)
    {
        return;
    }
    builder.write_render_target(0, color, RGColorAttachmentDesc::load());
    builder.read_depth_stencil(depth, {GRILoadAction::Load, GRIStoreAction::DontCare, k_far_depth});
    builder.add_pass("EditorGrid", RGPassType::Graphics,
                     [grid_mat, &view](const RGResources&, GRICommandList& cmd)
                     {
                         ShaderBinder binder(cmd, *grid_mat->get_pipeline_entry());
                         view.bind_frame(binder);
                         cmd.draw_primitives(6);
                     });
}

RGTextureHandle EditorSceneOverlay::draw_selection_mask(const SceneView& view, Entity selected, RGTextureHandle depth,
                                                        RGBuilder& builder)
{
    if (!selected.is_valid() || !m_sel_mask_rt)
    {
        return {};
    }
    if (!selected.has_component<MeshRendererComponent>())
    {
        return {};
    }

    const MeshRendererComponent& mrc      = selected.get_component<MeshRendererComponent>();
    const uint64_t               mesh_key = static_cast<uint64_t>(mrc.mesh_id);
    SharedPtr<RenderMesh>        mesh     = Renderer::get_resource_cache().find_mesh(mesh_key);
    if (!mesh)
    {
        return {};
    }

    SharedPtr<Material> surface;
    if (selected.has_component<MaterialComponent>() && selected.has_component<IDComponent>())
    {
        const uint64_t key =
            material_cache_key(selected.get_component<MaterialComponent>(), selected.get_component<IDComponent>().id);
        surface = Renderer::get_resource_cache().find_material(key);
    }
    const bool          masked = surface && surface->is_masked();
    SharedPtr<Material> sel_mat =
        selection_material(masked, surface ? surface->get_raster_desc().cull_mode : GRICullMode::Back);
    if (!sel_mat)
    {
        return {};
    }

    const TransformComponent& tc = selected.get_component<TransformComponent>();
    GPUInstanceData           inst;
    inst.world_matrix   = tc.to_mat4();
    inst.material_index = 0;
    inst.padding[0] = inst.padding[1] = inst.padding[2] = 0;
    const FrameUniformAllocator::Allocation instance =
        Renderer::get_frame_allocator().allocate(&inst, sizeof(GPUInstanceData));

    RGTextureHandle mask_rt = builder.import_texture("sel_mask", m_sel_mask_rt.get());
    builder.write_render_target(0, mask_rt, RGColorAttachmentDesc::clear({0.0f, 0.0f, 0.0f, 0.0f}));
    builder.read_depth_stencil(depth, {GRILoadAction::Load, GRIStoreAction::DontCare, k_far_depth});

    const MeshSlot slot = mesh->get_mesh_slot();
    builder.add_pass("SelectionMask", RGPassType::Graphics,
                     [&view, slot, sel_mat, surface, masked, instance](const RGResources&, GRICommandList& cmd)
                     {
                         GRIBuffer* global_vb = StaticGeometryBatcher::get().get_global_vb();
                         GRIBuffer* global_ib = StaticGeometryBatcher::get().get_global_ib();
                         if (!global_vb || !global_ib)
                         {
                             return;
                         }
                         ShaderBinder binder(cmd, *sel_mat->get_pipeline_entry());
                         view.bind_frame(binder);
                         binder.storage_buffer("g_instances", instance.buffer, instance.offset);
                         if (masked)
                         {
                             binder.uniform_buffer("g_material", surface->get_params_buffer());
                         }
                         cmd.set_vertex_buffer(global_vb);
                         cmd.set_index_buffer(global_ib, GRIIndexFormat::Uint32);
                         cmd.draw_indexed_primitives_instanced(slot.index_count, 1, 0, slot.first_index,
                                                               slot.base_vertex);
                     });

    return mask_rt;
}

void EditorSceneOverlay::draw_outline_composite(RGTextureHandle color, RGTextureHandle mask_rt, RGBuilder& builder)
{
    Material* outline_mat = EditorResourceCache::get().get_material(EditorMaterial::SelectionOutline).get();
    if (!mask_rt.is_valid() || !outline_mat)
    {
        return;
    }
    const OutlineParams                     params{{0.26f, 0.59f, 1.0f, 1.0f}, m_pixel_scale, {}};
    const FrameUniformAllocator::Allocation uniforms =
        Renderer::get_frame_allocator().allocate(&params, sizeof(params));

    builder.write_render_target(0, color, RGColorAttachmentDesc::load());
    builder.read_texture(mask_rt);
    builder.add_pass("OutlineComposite", RGPassType::Graphics,
                     [outline_mat, uniforms, mask_rt](const RGResources& resources, GRICommandList& cmd)
                     {
                         ShaderBinder binder(cmd, *outline_mat->get_pipeline_entry());
                         binder.texture("g_mask", resources.get(mask_rt));
                         binder.uniform_buffer("g_params", uniforms.buffer, uniforms.offset);
                         cmd.draw_primitives(3);
                     });
}

} // namespace Ignis

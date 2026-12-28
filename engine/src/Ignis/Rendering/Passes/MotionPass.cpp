#include "igpch.h"
#include "MotionPass.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

namespace
{

struct MotionParams
{
    Math::Mat4f previous_view_projection;
    Math::Vec4f previous_depth_plane;
};

} // namespace

const PipelineEntry* motion_pipeline(const Material& material)
{
    const uint32_t variant = material.is_transparent() ? 2u : (material.is_masked() ? 1u : 0u);
    const auto [vs, ps]    = Renderer::get_global_cache().get_motion_shaders(variant);
    if (!vs || !ps)
    {
        return nullptr;
    }

    RenderTargetLayout layout = RenderTargetLayout::single(GRIPixelFormat::RGBA16Float, GRIPixelFormat::Depth32Float);
    layout.colors[1]          = GRIPixelFormat::R8Unorm;
    layout.num_colors         = 2;
    GRIDepthStencilDesc ds;
    ds.depth_write = false;
    ds.depth_func  = GRICompareFunc::GreaterEqual;
    // Premultiplied: a mover's alpha of 1 replaces its velocity, a blended surface's 0 leaves it.
    GRIBlendDesc blend;
    blend.enable                    = true;
    blend.src_factor                = GRIBlendFactor::One;
    blend.dst_factor                = GRIBlendFactor::InvSrcAlpha;
    blend.src_alpha                 = GRIBlendFactor::One;
    blend.dst_alpha                 = GRIBlendFactor::InvSrcAlpha;
    const SharedPtr<Material> built = Renderer::get_material_factory().get_or_create(
        vs, ps, "standard_mesh", layout, ds, material.get_raster_desc(), blend);
    return built ? built->get_pipeline_entry() : nullptr;
}

namespace
{

void add_resolve_pass(RGBuilder& builder, RGTextureHandle depth, RGTextureHandle flat, bool farthest)
{
    builder.read_texture(depth);
    builder.write_depth_stencil(flat, {GRILoadAction::DontCare, GRIStoreAction::Store, k_far_depth});
    builder.add_pass("DepthResolve", RGPassType::Graphics,
                     [depth, farthest](const RGResources& resources, GRICommandList& cmd)
                     {
                         const SharedPtr<Material> material =
                             Renderer::get_global_cache().get_depth_resolve_material(farthest);
                         if (!material)
                         {
                             return;
                         }
                         ShaderBinder binder(cmd, *material->get_pipeline_entry());
                         binder.texture("g_depth", resources.get(depth));
                         cmd.draw_primitives(3);
                     });
}

} // namespace

RGTextureHandle add_depth_resolve(SceneView& view, RGBuilder& builder, RGTextureHandle depth)
{
    ViewState&            state = view.state();
    RGTextureDesc         desc{state.width, state.height, GRIPixelFormat::Depth32Float};
    const RGTextureHandle flat = builder.create_texture("depth_resolved", desc);
    add_resolve_pass(builder, depth, flat, false);
    return flat;
}

void add_farthest_depth_resolve(RGBuilder& builder, RGTextureHandle depth, RGTextureHandle flat)
{
    add_resolve_pass(builder, depth, flat, true);
}

MotionHandles add_motion_pass(SceneView& view, RGBuilder& builder, RGTextureHandle depth)
{
    ViewState&            state    = view.state();
    const RGTextureHandle velocity = builder.import_texture("velocity", state.velocity_rt.get());
    const RGTextureHandle reactive = builder.import_texture("reactive", state.reactive_rt.get());
    builder.write_render_target(0, velocity, RGColorAttachmentDesc::clear({0.0f, 0.0f, 0.0f, 0.0f}));
    builder.write_render_target(1, reactive, RGColorAttachmentDesc::clear({0.0f, 0.0f, 0.0f, 0.0f}));
    builder.read_depth_stencil(depth, {GRILoadAction::Load, GRIStoreAction::Store, k_far_depth});

    const MotionParams params{state.previous_view_projection, state.previous_depth_plane};
    builder.add_pass("Motion", RGPassType::Graphics,
                     [&state, params](const RGResources&, GRICommandList& cmd)
                     {
                         if (state.motion_draws.empty() || !bind_scene_geometry(cmd))
                         {
                             return;
                         }
                         const auto uniforms = Renderer::get_frame_allocator().allocate(&params, sizeof(params));
                         // Towards the camera: the same surface must pass against the depth it wrote itself.
                         cmd.set_depth_bias(4.0f, 1.0f, false);
                         const PipelineEntry*   current = nullptr;
                         Optional<ShaderBinder> binder;
                         for (uint32_t i = 0; i < static_cast<uint32_t>(state.motion_draws.size()); ++i)
                         {
                             const MotionDraw& draw = state.motion_draws[i];
                             if (draw.pipeline != current)
                             {
                                 current = draw.pipeline;
                                 binder.emplace(cmd, *current);
                                 bind_view_frame(state, *binder);
                                 binder->uniform_buffer("g_motion_params", uniforms.buffer, uniforms.offset);
                             }
                             cmd.set_front_face(draw.mirrored);
                             binder->storage_buffer("g_motion", state.frame_buffers().motion.get(),
                                                    i * static_cast<uint32_t>(sizeof(GPUMotionInstance)));
                             binder->uniform_buffer("g_material", draw.material->get_params_buffer()
                                                                      ? draw.material->get_params_buffer()
                                                                      : Renderer::get_default_material_params());
                             cmd.draw_indexed_primitives_instanced(draw.slot.index_count, 1, 0, draw.slot.first_index,
                                                                   draw.slot.base_vertex);
                         }
                     });
    return {velocity, reactive};
}

} // namespace Ignis

#include "igpch.h"
#include "ShadowAtlasDebugPass.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"
#include "Ignis/Rendering/ShadowMaps/Shadows.h"

namespace Ignis
{

namespace
{

struct AtlasTile
{
    float    rect[4]; // x, y, size in the atlas's own 0 to 1, and fade
    uint32_t cascade;
    uint32_t cached;
    uint32_t pad[2];
};

struct AtlasParams
{
    uint32_t  size[2];
    uint32_t  count;
    uint32_t  present; // bit 0: the local atlas, bit 1: the cascades
    AtlasTile tiles[k_shadow_cascades + k_max_local_shadows];
};

} // namespace

RGTextureHandle add_shadow_atlas_debug_pass(SceneView& view, RGBuilder& builder, const ShadowAtlases& atlases)
{
    const ViewState& state = view.state();

    AtlasParams params{};
    params.size[0] = state.width;
    params.size[1] = state.height;
    params.present = (atlases.local.is_valid() ? 1u : 0u) | (atlases.cascades.is_valid() ? 2u : 0u);
    for (const ShadowDraw& draw : state.shadow_draws)
    {
        const ShadowView& shadow     = draw.view;
        const float       scale      = 1.0f / (shadow.cascade ? 2 * shadow.size : k_shadow_atlas);
        params.tiles[params.count++] = {{shadow.x * scale, shadow.y * scale, shadow.size * scale, shadow.fade},
                                        shadow.cascade ? 1u : 0u,
                                        draw.cached ? 1u : 0u,
                                        {}};
    }

    const RGTextureHandle out = builder.create_texture(
        "shadow_atlas_debug", {state.width, state.height, GRIPixelFormat::RGBA16Float, 1, 1, true});
    // What is missing is never read, so either atlas fills the other's slot.
    const RGTextureHandle local    = atlases.local.is_valid() ? atlases.local : atlases.cascades;
    const RGTextureHandle cascades = atlases.cascades.is_valid() ? atlases.cascades : atlases.local;
    if (params.present)
    {
        builder.read_storage_texture(local);
        builder.read_storage_texture(cascades);
    }
    builder.write_storage_texture(out);
    builder.add_compute_pass("ShadowAtlasDebug",
                             [params, local, cascades, out](const RGResources& resources, GRICommandList& cmd)
                             {
                                 const auto pipeline = Renderer::get_global_cache().get_atlas_debug_pipeline();
                                 if (!pipeline || !params.present)
                                 {
                                     return;
                                 }
                                 ShaderBinder binder(cmd, *pipeline);
                                 const auto   uniforms =
                                     Renderer::get_frame_allocator().allocate(&params, sizeof(params));
                                 binder.uniform_buffer("g_params", uniforms.buffer, uniforms.offset);
                                 binder.storage_texture("g_local", resources.get(local));
                                 binder.storage_texture("g_cascades", resources.get(cascades));
                                 binder.storage_texture("g_out", resources.get(out));
                                 cmd.dispatch((params.size[0] + 7) / 8, (params.size[1] + 7) / 8, 1);
                             });
    return out;
}

} // namespace Ignis

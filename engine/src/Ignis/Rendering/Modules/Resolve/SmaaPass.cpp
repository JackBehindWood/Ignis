#include "igpch.h"
#include "SmaaPass.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"

#include "AreaTex.h"
#include "SearchTex.h"

namespace Ignis
{

void create_smaa_tables(SmaaPipelines& pipelines)
{
    Vector<uint8_t> texels(AREATEX_WIDTH * AREATEX_HEIGHT * 4);
    for (size_t i = 0; i < AREATEX_WIDTH * AREATEX_HEIGHT; ++i)
    {
        texels[i * 4 + 0] = areaTexBytes[i * 2 + 0];
        texels[i * 4 + 1] = areaTexBytes[i * 2 + 1];
    }
    GRITexture2DDesc area;
    area.width             = AREATEX_WIDTH;
    area.height            = AREATEX_HEIGHT;
    area.format            = GRIPixelFormat::RGBA8Unorm;
    area.initial_data      = texels.data();
    area.initial_data_size = static_cast<uint32_t>(texels.size());
    pipelines.area         = RenderSystem::get_gri()->create_texture2d(area);

    GRITexture2DDesc search;
    search.width             = SEARCHTEX_WIDTH;
    search.height            = SEARCHTEX_HEIGHT;
    search.format            = GRIPixelFormat::R8Unorm;
    search.initial_data      = searchTexBytes;
    search.initial_data_size = SEARCHTEX_SIZE;
    pipelines.search         = RenderSystem::get_gri()->create_texture2d(search);
}

RGTextureHandle add_smaa(SceneView& view, float exposure, RGBuilder& builder, RGTextureHandle color,
                         const SmaaPipelines& pipelines)
{
    const ViewState& state  = view.state();
    const float      width  = static_cast<float>(state.width);
    const float      height = static_cast<float>(state.height);

    const auto add = [&](const char* name, const char* target, GRIPixelFormat format, uint32_t pass,
                         Array<RGTextureHandle, 2> inputs, bool tables)
    {
        const RGTextureHandle out = builder.create_texture(target, {state.width, state.height, format});
        for (const RGTextureHandle input : inputs)
        {
            if (input.is_valid())
            {
                builder.read_texture(input);
            }
        }
        // Edges and weights are written only where there are any.
        builder.write_render_target(0, out, {GRILoadAction::Clear, GRIStoreAction::Store, {}});
        builder.add_pass(
            name, RGPassType::Graphics,
            [inputs, tables, exposure, width, height, material = pipelines.passes[pass], area = pipelines.area,
             search = pipelines.search](const RGResources& resources, GRICommandList& cmd)
            {
                if (!material)
                {
                    return;
                }
                ShaderBinder binder(cmd, *material->get_pipeline_entry());
                const float  params[8] = {1.0f / width, 1.0f / height, width, height, exposure, 0.0f, 0.0f, 0.0f};
                const auto   uniforms  = Renderer::get_frame_allocator().allocate(params, sizeof(params));
                binder.uniform_buffer("g_smaa", uniforms.buffer, uniforms.offset);
                binder.texture("g_input", resources.get(inputs[0]));
                if (inputs[1].is_valid())
                {
                    binder.texture("g_second", resources.get(inputs[1]));
                }
                if (tables)
                {
                    binder.texture("g_second", area.get());
                    binder.texture("g_third", search.get());
                }
                cmd.draw_primitives(3);
            });
        return out;
    };

    const RGTextureHandle shown = add("SmaaPrepare", "smaa_shown", GRIPixelFormat::RGBA16Float, 0, {color, {}}, false);
    const RGTextureHandle edges = add("SmaaEdges", "smaa_edges", GRIPixelFormat::RGBA8Unorm, 1, {shown, {}}, false);
    const RGTextureHandle weights =
        add("SmaaWeights", "smaa_weights", GRIPixelFormat::RGBA8Unorm, 2, {edges, {}}, true);
    return add("SmaaBlend", "smaa_color", GRIPixelFormat::RGBA16Float, 3, {shown, weights}, false);
}

} // namespace Ignis

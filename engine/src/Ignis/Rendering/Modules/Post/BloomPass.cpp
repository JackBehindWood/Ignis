#include "igpch.h"
#include "BloomPass.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

namespace
{

constexpr uint32_t k_levels   = 6;
constexpr uint32_t k_smallest = 8; // no level is halved below this

void add_level(RGBuilder& builder, const char* name, SharedPtr<Material> material, RGTextureHandle source,
               RGTextureHandle level, RGTextureHandle output, const Array<float, 4>& params)
{
    builder.read_texture(source);
    if (level.is_valid())
    {
        builder.read_texture(level);
    }
    builder.write_render_target(0, output, {GRILoadAction::DontCare, GRIStoreAction::Store, {}});
    builder.add_pass(name, RGPassType::Graphics,
                     [material, source, level, params](const RGResources& resources, GRICommandList& cmd)
                     {
                         if (!material)
                         {
                             return;
                         }
                         ShaderBinder binder(cmd, *material->get_pipeline_entry());
                         const auto   uniforms =
                             Renderer::get_frame_allocator().allocate(params.data(), sizeof(float) * params.size());
                         binder.uniform_buffer("g_params", uniforms.buffer, uniforms.offset);
                         binder.texture("g_source", resources.get(source));
                         if (level.is_valid())
                         {
                             binder.texture("g_level", resources.get(level));
                         }
                         cmd.draw_primitives(3);
                     });
}

} // namespace

RGTextureHandle add_bloom_passes(SceneView& view, RGBuilder& builder, RGTextureHandle color)
{
    const ViewState&         state = view.state();
    const GlobalEngineCache& cache = Renderer::get_global_cache();

    Vector<RGTextureDesc>   sizes;
    Vector<RGTextureHandle> down;
    uint32_t                width = state.width, height = state.height;
    while (sizes.size() < k_levels && Math::min(width, height) >= k_smallest * 2)
    {
        width /= 2;
        height /= 2;
        sizes.push_back({width, height, GRIPixelFormat::RGBA16Float});
    }
    if (sizes.empty())
    {
        return {};
    }

    const float     exposure = std::exp2(state.develop.exposure);
    RGTextureHandle source   = color;
    for (size_t i = 0; i < sizes.size(); ++i)
    {
        down.push_back(builder.create_texture("bloom_down", sizes[i]));
        add_level(builder, "BloomDown", cache.get_bloom_material(false), source, {}, down[i],
                  {i == 0 ? 1.0f : 0.0f, exposure, 0.0f, 0.0f});
        source = down[i];
    }
    for (size_t i = sizes.size() - 1; i-- > 0;)
    {
        const RGTextureHandle up = builder.create_texture("bloom_up", sizes[i]);
        add_level(builder, "BloomUp", cache.get_bloom_material(true), source, down[i], up,
                  {0.0f, exposure, state.post.bloom_scatter, 0.0f});
        source = up;
    }
    return source;
}

} // namespace Ignis

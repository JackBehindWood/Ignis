#include "igpch.h"
#include "Pyramids.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

namespace
{

constexpr uint32_t k_max_levels = 7;

struct PyramidNames
{
    const char* source;
    const char* output;
};

constexpr PyramidNames k_depth{"g_depth_source", "g_depth"};
constexpr PyramidNames k_colour{"g_colour_source", "g_colour"};

void dispatch_level(GRICommandList& cmd, const ComputePipelineEntry& pipeline, PyramidNames names, GRITexture2D* source,
                    uint32_t source_mip, GRITexture2D* output, uint32_t mip, float colour_scale)
{
    ShaderBinder binder(cmd, pipeline);
    const float  params[4] = {colour_scale, 0.0f, 0.0f, 0.0f};
    const auto   uniforms  = Renderer::get_frame_allocator().allocate(params, sizeof(params));
    binder.uniform_buffer("g_params", uniforms.buffer, uniforms.offset);
    binder.storage_texture(names.source, source, source_mip);
    binder.storage_texture(names.output, output, mip);
    const uint32_t width  = Math::max(output->get_width() >> mip, 1u);
    const uint32_t height = Math::max(output->get_height() >> mip, 1u);
    cmd.dispatch((width + 7) / 8, (height + 7) / 8, 1);
}

RGTextureHandle add_pyramid(RGBuilder& builder, const char* name, PyramidNames names,
                            SharedPtr<ComputePipelineEntry> base, SharedPtr<ComputePipelineEntry> down,
                            RGTextureHandle source, GRITexture2D* target, uint32_t levels, float colour_scale)
{
    const RGTextureHandle pyramid = builder.import_texture(name, target);
    builder.read_storage_texture(source);
    builder.write_storage_texture(pyramid);
    builder.add_compute_pass(
        name,
        [names, base, down, source, pyramid, levels, colour_scale](const RGResources& resources, GRICommandList& cmd)
        {
            if (!base || !down)
            {
                return;
            }
            GRITexture2D* output = resources.get(pyramid);
            dispatch_level(cmd, *base, names, resources.get(source), 0, output, 0, colour_scale);
            for (uint32_t mip = 1; mip < levels; ++mip)
            {
                dispatch_level(cmd, *down, names, output, mip - 1, output, mip, colour_scale);
            }
        });
    return pyramid;
}

GRITexture2D* pyramid_target(GRITexture2DPtr& texture, const ViewState& state, GRIPixelFormat format)
{
    if (!texture)
    {
        GRITexture2DDesc desc;
        desc.width                  = state.width;
        desc.height                 = state.height;
        desc.format                 = format;
        desc.num_mip_levels         = pyramid_levels(state.width, state.height);
        desc.allow_unordered_access = true;
        texture                     = RenderSystem::get_gri()->create_texture2d(desc);
    }
    return texture.get();
}

} // namespace

uint32_t pyramid_levels(uint32_t width, uint32_t height)
{
    uint32_t levels = 1;
    while (levels < k_max_levels && (Math::min(width, height) >> levels) > 0)
    {
        ++levels;
    }
    return levels;
}

RGTextureHandle add_depth_pyramid(SceneView& view, RGBuilder& builder, RGTextureHandle depth)
{
    ViewState&              state     = view.state();
    const PyramidPipelines& pipelines = Renderer::get_global_cache().get_pyramid_pipelines();
    return add_pyramid(builder, "DepthPyramid", k_depth, pipelines.depth_base, pipelines.depth_down, depth,
                       pyramid_target(state.depth_pyramid_rt, state, GRIPixelFormat::R32Float),
                       pyramid_levels(state.width, state.height), 0.0f);
}

RGTextureHandle add_colour_pyramid(SceneView& view, RGBuilder& builder, RGTextureHandle lit, float scale)
{
    ViewState&              state     = view.state();
    const PyramidPipelines& pipelines = Renderer::get_global_cache().get_pyramid_pipelines();
    return add_pyramid(builder, "ColourPyramid", k_colour, pipelines.colour_base, pipelines.colour_down, lit,
                       pyramid_target(state.colour_pyramid_rt, state, GRIPixelFormat::RGBA16Float),
                       pyramid_levels(state.width, state.height), scale);
}

void add_colour_history(SceneView& view, RGBuilder& builder, RGTextureHandle lit, RGTextureHandle history)
{
    ViewState&              state     = view.state();
    const PyramidPipelines& pipelines = Renderer::get_global_cache().get_pyramid_pipelines();
    builder.read_storage_texture(lit);
    builder.write_storage_texture(history);
    builder.add_compute_pass(
        "ColourHistory",
        [copy = pipelines.colour_base, lit, history](const RGResources& resources, GRICommandList& cmd)
        {
            if (copy)
            {
                dispatch_level(cmd, *copy, k_colour, resources.get(lit), 0, resources.get(history), 0, 1.0f);
            }
        });
    state.history_pre_exposure = state.pre_exposure;
}

} // namespace Ignis

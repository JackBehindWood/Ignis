#include "igpch.h"
#include "PostModule.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Resources/GlobalEngineCache.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"
#include "Ignis/Rendering/Modules/Post/BloomPass.h"
#include "Ignis/Rendering/Modules/Post/PostSettings.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/Modules/Post/WhiteBalance.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

namespace
{

struct PostParams
{
    float       bloom;
    float       vignette;
    float       contrast;
    float       saturation;
    Math::Vec3f cone_scale;
    float       lut_strength;
    Math::Vec3f lift;
    float       dither;
    Math::Vec3f gamma;
    float       shown;
    Math::Vec3f gain;
    float       _pad;
};

// The view's own: neutral where its effects are turned off.
struct PostViewState final : ModuleViewState
{
    PostSettings settings;
};

} // namespace

void PostModule::prepare(PrepareContext& context)
{
    PostSettings& settings = context.view.state().state_of<PostViewState>(*this).settings;
    settings               = context.scene.settings.get<PostSettings>();
    if (!context.view.post_effects)
    {
        settings              = {};
        settings.lut_strength = 0.0f;
    }
}

void PostModule::create_pipelines(PipelineContext& context)
{
    for (uint32_t up = 0; up < m_bloom.size(); ++up)
    {
        ShaderCompilerOptions options;
        options.defines = {{"IG_UP", up != 0 ? "1" : "0"}};
        m_bloom[up] =
            context.fullscreen("modules/post/bloom.hlsl", options,
                               RenderTargetLayout::single(GRIPixelFormat::RGBA16Float, GRIPixelFormat::Unknown));
    }
}

void PostModule::develop(DevelopContext& context)
{
    SceneView&          view     = context.view;
    const PostSettings& settings = view.state().state_of<PostViewState>(*this).settings;
    const uint32_t      shown    = view.post_debug_mode();

    RGTextureHandle bloom;
    if (!view.replaces_image() && settings.bloom && (settings.bloom_intensity > 0.0f || shown == 1))
    {
        bloom = add_bloom_passes(view, context.builder, context.color, m_bloom, settings.bloom_scatter);
    }

    const Math::Vec3f cones = white_balance_scale(settings.temperature, settings.tint);
    PostParams        params{};
    params.bloom        = settings.bloom ? settings.bloom_intensity : 0.0f;
    params.vignette     = settings.vignette;
    params.contrast     = settings.contrast;
    params.saturation   = settings.saturation;
    params.cone_scale   = cones;
    params.lut_strength = settings.lut && shown == 0 ? settings.lut_strength : 0.0f;
    params.lift         = settings.lift;
    params.dither       = view.dither && shown != 2 ? 1.0f : 0.0f;
    params.gamma        = settings.gamma;
    params.shown        = shown == 1 ? 1.0f : 0.0f;
    params.gain         = settings.gain;
    const auto uniforms = Renderer::get_frame_allocator().allocate(&params, sizeof(params));

    // A shader that names a texture needs one bound, used or not.
    const GRITexture2DPtr lut = settings.lut ? settings.lut : Renderer::get_global_cache().get_identity_lut();
    context.published.add("g_post", uniforms.buffer, uniforms.offset);
    context.published.add("g_bloom", bloom.is_valid() ? bloom : context.color);
    context.published.add("g_lut", context.builder.import_texture("colour_lut", lut.get()));
}

} // namespace Ignis

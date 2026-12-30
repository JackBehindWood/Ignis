#include "igpch.h"
#include "ResolveModule.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Modules/Resolve/ColourResolvePass.h"
#include "Ignis/Rendering/Resources/GlobalEngineCache.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"
#include "Ignis/Rendering/Modules/Resolve/TemporalPass.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGBlackboard.h"

namespace Ignis
{

void ResolveModule::create_pipelines(PipelineContext& context)
{
    m_colour_resolve = nullptr;
    if (context.samples > 1)
    {
        ShaderCompilerOptions options;
        options.defines = {{"IG_SAMPLES", std::to_string(context.samples)}};
        m_colour_resolve =
            context.fullscreen("modules/resolve/colour_resolve.hlsl", options,
                               RenderTargetLayout::single(GRIPixelFormat::RGBA16Float, GRIPixelFormat::Unknown));
    }
    for (uint32_t debug_view = 0; debug_view < m_temporal.size(); ++debug_view)
    {
        RenderTargetLayout targets = RenderTargetLayout::single(GRIPixelFormat::RGBA16Float, GRIPixelFormat::Unknown);
        targets.colors[1]          = GRIPixelFormat::R16Float;
        targets.colors[2]          = debug_view != 0 ? GRIPixelFormat::RGBA16Float : GRIPixelFormat::Unknown;
        targets.num_colors         = debug_view != 0 ? 3 : 2;
        ShaderCompilerOptions options;
        options.defines        = {{"IG_DEBUG_VIEW", std::to_string(debug_view)}};
        m_temporal[debug_view] = context.fullscreen("modules/resolve/temporal.hlsl", options, targets);
    }
    for (uint32_t pass = 0; pass < m_smaa.passes.size(); ++pass)
    {
        const GRIPixelFormat format = pass == 0 || pass == 3 ? GRIPixelFormat::RGBA16Float : GRIPixelFormat::RGBA8Unorm;
        ShaderCompilerOptions options;
        options.defines     = {{"IG_SMAA_PASS", std::to_string(pass)}};
        m_smaa.passes[pass] = context.fullscreen("modules/resolve/smaa.hlsl", options,
                                                 RenderTargetLayout::single(format, GRIPixelFormat::Unknown));
    }
    create_smaa_tables(m_smaa);
}

void ResolveModule::configure(ViewRequest& request)
{
    if (request.view.state().temporal)
    {
        request.needs.flat_image_depth = true;
        request.needs.motion           = true;
    }
}

void ResolveModule::record(RecordPoint point, RecordContext& context)
{
    if (point != RecordPoint::Image)
    {
        return;
    }
    SceneView&       view   = context.view;
    const ViewState& state  = view.state();
    SurfaceImages&   images = *context.blackboard.find<SurfaceImages>();
    if (state.samples > 1)
    {
        // Scene debug views hold display colours, which average evenly. The others replace the image later, and the
        // lit frame under them is still read back.
        const float exposure = view.scene_debug_mode() != 0 ? 0.0f : Math::exp2(state.develop.exposure);
        images.color         = add_colour_resolve(view, exposure, context.builder, images.color, m_colour_resolve);
    }
    if (state.temporal)
    {
        images.color = add_temporal_pass(view, context.scene, context.builder, images.color, images.flat_depth,
                                         *context.blackboard.find<MotionHandles>(),
                                         *context.blackboard.find<RGHistoryTextureHandles>(), m_temporal);
    }
    if (view.smaa && view.scene_debug_mode() == 0)
    {
        images.color = add_smaa(view, Math::exp2(state.develop.exposure), context.builder, images.color, m_smaa);
    }
}

} // namespace Ignis

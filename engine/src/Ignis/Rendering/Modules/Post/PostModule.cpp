#include "igpch.h"
#include "PostModule.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Modules/Post/BloomPass.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"

namespace Ignis
{

void PostModule::develop(DevelopContext& context)
{
    const PostSettings& settings = context.view.state().post;
    if (!context.view.replaces_image() && settings.bloom &&
        (settings.bloom_intensity > 0.0f || context.view.post_debug_mode() == 1))
    {
        context.published.add("g_bloom", add_bloom_passes(context.view, context.builder, context.color));
    }
}

} // namespace Ignis

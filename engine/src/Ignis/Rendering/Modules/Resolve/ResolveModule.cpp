#include "igpch.h"
#include "ResolveModule.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Modules/Resolve/TemporalPass.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGBlackboard.h"

namespace Ignis
{

void ResolveModule::configure(ViewRequest& request)
{
    if (request.view.state().temporal)
    {
        request.flat_image = true;
        request.motion     = true;
    }
}

void ResolveModule::record(RecordPoint point, RecordContext& context)
{
    if (point != RecordPoint::Image || !context.view.state().temporal)
    {
        return;
    }
    SurfaceImages& images = *context.blackboard.find<SurfaceImages>();
    images.color = add_temporal_pass(context.view, context.scene, context.builder, images.color, images.flat_depth,
                                     *context.blackboard.find<MotionHandles>(),
                                     *context.blackboard.find<RGHistoryTextureHandles>());
}

} // namespace Ignis

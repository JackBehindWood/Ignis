#pragma once

#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGResource.h"

namespace Ignis
{
class RGBuilder;

// Fills in the frame data and pass constants that slice the camera's frustum, from the lights it has to hold.
void prepare_light_clusters(ViewState& state, const CameraData& camera, GPUFrameData& frame, bool clustered);

// The cluster light lists; invalid when the view shades without clusters.
RGBufferHandle add_light_cluster_pass(SceneView& view, RGBuilder& builder);

} // namespace Ignis

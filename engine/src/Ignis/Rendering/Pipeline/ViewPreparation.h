#pragma once

#include "Ignis/Rendering/Pipeline/SceneView.h"

namespace Ignis
{

// Uploads what the view's passes read this frame and builds their draw lists. Needs an open renderer frame.
void prepare_view(SceneView& view, const RenderScene& rs);

} // namespace Ignis

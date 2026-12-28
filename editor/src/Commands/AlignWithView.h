#pragma once

#include "Commands/ComponentStateCmd.h"
#include <Ignis/Rendering/Pipeline/CameraData.h>

namespace Ignis
{

// Moves an entity to the viewer: a camera then sees what the viewer saw, a spot or sun aims where it looked.
void align_with_view(Scene& scene, Entity entity, const CameraData& view, CommandDispatcher& dispatcher);

} // namespace Ignis

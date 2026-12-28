#pragma once

#include "Editing/SceneEditorContext.h"

namespace Ignis
{

// Play controls and gizmo mode, centred at the top of the viewport; camera, view mode and rendering at its left.
// True when the mouse is on any of it.
bool draw_toolbar_overlay(SceneEditorContext* data);

} // namespace Ignis

#pragma once

#include "Commands/CommandDispatcher.h"
#include "Editing/SceneEditorContext.h"
#include <Ignis/Reflection/TypeInfo.h>
#include <Ignis/Scene/Components/Components.h>

namespace Ignis::InspectorUI
{

void draw_script(ScriptComponent& component, bool locked);

} // namespace Ignis::InspectorUI

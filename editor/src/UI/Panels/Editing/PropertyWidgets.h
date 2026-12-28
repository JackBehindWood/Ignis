#pragma once

#include "Commands/CommandDispatcher.h"
#include "Editing/SceneEditorContext.h"
#include <Ignis/Reflection/TypeInfo.h>
#include <Ignis/Scene/Components/Components.h>

namespace Ignis::InspectorUI
{

void draw_property(const Reflect::TypeInfo& type, const Reflect::Property& property, void* object);
void draw_properties(const Reflect::TypeInfo& type, void* object);
// Labels on the left, values filling the rest.
void draw_script_properties(const Reflect::TypeInfo& type, void* object);

} // namespace Ignis::InspectorUI

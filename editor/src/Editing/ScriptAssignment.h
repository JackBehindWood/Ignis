#pragma once

#include "Assets/Browser/AssetDragPayload.h"
#include <Ignis/Reflection/TypeInfo.h>
#include <Ignis/Scene/Components/Components.h>

namespace Ignis
{

void assign_script(ScriptComponent& component, const String& name);

// The header declares the class; a .cpp only holds its method bodies.
bool is_script_drop(const AssetDragPayload& payload);
// A script's class is named after its file.
String script_name(const AssetDragPayload& payload);

// The saved form of an object's reflected fields, and the way back.
String save_values(const Reflect::TypeInfo& type, const void* object);
void   load_values(const Reflect::TypeInfo& type, void* object, const String& saved);
// Writes what changed since `before` into `saved`, keeping keys the type no longer has.
bool merge_values(const Reflect::TypeInfo& type, const void* object, const String& before, String& saved);

} // namespace Ignis

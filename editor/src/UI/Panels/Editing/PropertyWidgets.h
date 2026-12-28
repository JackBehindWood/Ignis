#pragma once

#include "Commands/CommandDispatcher.h"
#include "Editing/ComponentDefaults.h"
#include "Editing/SceneEditorContext.h"
#include <Ignis/Reflection/TypeInfo.h>
#include <Ignis/Scene/Components/Components.h>

namespace Ignis::InspectorUI
{

// What the rows of one component or script share.
struct PropertyView
{
    const PropertyFilter& filter;
    String                component;
    // Saved values of an untouched one, for the reset arrows.
    String defaults;
};

using PropertyPredicate = bool (*)(const Reflect::Property& property, const void* object);

// Three columns: label, value and reset arrow. Rows are only valid between these.
bool begin_property_table();
void end_property_table();
// Starts a row and leaves the cursor in its value column.
void property_row(const char* label, const char* tooltip = nullptr);
void draw_property_rows(const PropertyView& view, const Reflect::TypeInfo& type, void* object,
                        PropertyPredicate keep = nullptr);

} // namespace Ignis::InspectorUI

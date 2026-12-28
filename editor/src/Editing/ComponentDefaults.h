#pragma once

#include <Ignis/Reflection/TypeInfo.h>

namespace Ignis
{

// The saved values of a newly made component or script of this type.
String default_values(const Reflect::TypeInfo& type);
bool   is_default(const Reflect::TypeInfo& type, const char* property, const void* object, const String& defaults);
void   reset_property(const Reflect::TypeInfo& type, const char* property, void* object, const String& defaults);

// The property panel's search box.
struct PropertyFilter
{
    String query;

    bool shows_component(const String& title) const;
    bool shows_property(const String& component, const String& label, const String& category) const;
};

} // namespace Ignis

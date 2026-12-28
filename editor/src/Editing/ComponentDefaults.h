#pragma once

#include <Ignis/Asset/Asset.h>
#include <Ignis/Reflection/TypeInfo.h>

namespace Ignis
{

// The saved values of a newly made component or script of this type.
// `fallback_mesh` is what the inspector gives a new mesh renderer.
String         default_values(const Reflect::TypeInfo& type, AssetID fallback_mesh = AssetID{0});
Vector<String> changed_properties(const Reflect::TypeInfo& type, const void* object, const String& defaults);
void reset_property(const Reflect::TypeInfo& type, const char* property, void* object, const String& defaults);

// The property panel's search box.
struct PropertyFilter
{
    String query;

    bool shows_component(const String& title) const;
    bool shows_any(const String& component, const Reflect::TypeInfo& type) const;
    bool shows_property(const String& component, const String& label, const String& category) const;
};

} // namespace Ignis

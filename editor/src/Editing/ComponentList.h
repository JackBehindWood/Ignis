#pragma once

#include "Commands/CommandDispatcher.h"
#include <Ignis/Asset/Asset.h>
#include <Ignis/Reflection/TypeInfo.h>
#include <Ignis/Scene/Entity.h>

namespace Ignis
{

// "cast_shadows" becomes "Cast Shadows".
String prettify(StringView name);

String property_label(const Reflect::Property& property);

// Whether the inspector offers and shows this component type.
bool   is_listed(const Reflect::TypeInfo& type);
String component_title(const Reflect::TypeInfo& type);

void add_component(Scene& scene, Entity entity, const Reflect::TypeInfo& type, AssetID fallback_mesh,
                   CommandDispatcher& dispatcher);

// A property's edit_if names a bool that has to be set.
bool is_enabled(const Reflect::TypeInfo& type, const Reflect::Property& property, void* object);

} // namespace Ignis

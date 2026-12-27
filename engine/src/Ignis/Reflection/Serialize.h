#pragma once

#include "Ignis/Reflection/TypeInfo.h"
#include "yaml-cpp/yaml.h"

namespace Ignis::Reflect
{

// Writes the object's saved properties as key and value pairs into the open map.
void save_fields(const TypeInfo& type, const void* object, YAML::Emitter& out);
// Missing keys keep their value; a bad value is reported and keeps its value.
void load_fields(const TypeInfo& type, void* object, const YAML::Node& node);
bool has_field(const TypeInfo& type, StringView key);

} // namespace Ignis::Reflect

#include "igpch.h"
#include "Ignis/Reflection/Serialize.h"

namespace Ignis::Reflect
{

void save_fields(const TypeInfo& type, const void* object, YAML::Emitter& out)
{
    for (const Property& property : type.properties)
    {
        if (!has_flag(property.flags, PropertyFlags::Save))
        {
            continue;
        }
        const TypeInfo& value = property.type();
        out << YAML::Key << property.name << YAML::Value;
        value.save(value, property.get(const_cast<void*>(object)), out);
    }
}

void load_fields(const TypeInfo& type, void* object, const YAML::Node& node)
{
    for (const Property& property : type.properties)
    {
        if (!has_flag(property.flags, PropertyFlags::Save))
        {
            continue;
        }
        const char* key = property.name;
        if (!node[key] && property.meta.renamed_from)
        {
            key = property.meta.renamed_from;
        }
        const YAML::Node child = node[key];
        if (!child)
        {
            continue;
        }
        const TypeInfo& value = property.type();
        if (!value.load(value, property.get(object), child))
        {
            IG_CORE_WARN("Reflection: bad value for '{}.{}', keeping the default", type.name, property.name);
        }
    }
}

bool has_field(const TypeInfo& type, StringView key)
{
    return std::ranges::any_of(
        type.properties, [key](const Property& property)
        { return key == property.name || (property.meta.renamed_from && key == property.meta.renamed_from); });
}

} // namespace Ignis::Reflect

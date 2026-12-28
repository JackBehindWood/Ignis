#include "edpch.h"
#include "Editing/ScriptAssignment.h"
#include <Ignis/Reflection/Serialize.h>

namespace Ignis
{

void assign_script(ScriptComponent& component, const String& name)
{
    if (name != component.script_class)
    {
        component.script_class = name;
        component.saved_properties.clear();
    }
}

bool is_script_drop(const AssetDragPayload& payload)
{
    return payload.count > 0 && std::strcmp(payload.items[0].extension, ".h") == 0;
}

String script_name(const AssetDragPayload& payload)
{
    return Path(payload.items[0].rel_path).stem().string();
}

String save_values(const Reflect::TypeInfo& type, const void* object)
{
    YAML::Emitter out;
    out << YAML::BeginMap;
    Reflect::save_fields(type, object, out);
    out << YAML::EndMap;
    return out.c_str();
}

void load_values(const Reflect::TypeInfo& type, void* object, const String& saved)
{
    const YAML::Node node = YAML::Load(saved);
    if (node.IsMap())
    {
        Reflect::load_fields(type, object, node);
    }
}

bool merge_values(const Reflect::TypeInfo& type, const void* object, const String& before, String& saved)
{
    const String after = save_values(type, object);
    if (after == before)
    {
        return false;
    }
    YAML::Node merged = YAML::Load(saved);
    for (const auto& entry : YAML::Load(after))
    {
        merged[entry.first.as<std::string>()] = entry.second;
    }
    saved = YAML::Dump(merged);
    return true;
}

} // namespace Ignis

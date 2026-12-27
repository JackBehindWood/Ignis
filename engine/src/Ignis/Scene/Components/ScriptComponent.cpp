#include "igpch.h"
#include "Ignis/Scene/Components/ScriptComponent.h"
#include "Ignis/Reflection/Serialize.h"
#include "Ignis/Reflection/TypeRegistry.h"

namespace Ignis
{

void ScriptComponent::reflect_save(const ScriptComponent& component, YAML::Emitter& out)
{
    const YAML::Node saved  = YAML::Load(component.saved_properties);
    const auto*      script = Reflect::TypeRegistry::find(component.script_class, Reflect::TypeKind::Script);

    if (!component.instance || !script)
    {
        if (saved.IsMap())
        {
            out << YAML::Key << k_reflect_key << YAML::Value << saved;
        }
        return;
    }

    out << YAML::Key << k_reflect_key << YAML::Value << YAML::BeginMap;
    Reflect::save_fields(*script, script->script->object(*component.instance), out);
    if (saved.IsMap())
    {
        for (const auto& entry : saved)
        {
            if (!Reflect::has_field(*script, entry.first.as<std::string>()))
            {
                out << YAML::Key << entry.first << YAML::Value << entry.second;
            }
        }
    }
    out << YAML::EndMap;
}

void ScriptComponent::reflect_loaded(ScriptComponent& component, const YAML::Node& node)
{
    const YAML::Node properties = node[k_reflect_key];
    component.saved_properties  = properties ? YAML::Dump(properties) : String{};
}

} // namespace Ignis

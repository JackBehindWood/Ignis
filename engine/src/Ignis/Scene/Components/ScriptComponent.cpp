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

void ScriptComponent::reflect_loaded(Entity& entity, ScriptComponent& component, const YAML::Node& node)
{
    const YAML::Node properties = node[k_reflect_key];
    if (properties)
    {
        component.saved_properties = YAML::Dump(properties);
    }

    const auto* script = Reflect::TypeRegistry::find(component.script_class, Reflect::TypeKind::Script);
    if (!script)
    {
        return;
    }
    component.instance           = script->script->create();
    component.instance->m_entity = entity;
    if (properties && properties.IsMap())
    {
        Reflect::load_fields(*script, script->script->object(*component.instance), properties);
    }
    component.instance->create();
}

} // namespace Ignis

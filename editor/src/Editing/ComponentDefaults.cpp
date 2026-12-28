#include "edpch.h"
#include "Editing/ComponentDefaults.h"
#include "Editing/ScriptAssignment.h"
#include "Utils/UIUtils.h"
#include <Ignis/Scene/Scene.h>
#include <yaml-cpp/yaml.h>

namespace Ignis
{

String default_values(const Reflect::TypeInfo& type)
{
    if (type.script)
    {
        const auto instance = type.script->create();
        return save_values(type, type.script->object(*instance));
    }
    Scene  blank;
    Entity sample = blank.create_entity("sample");
    type.component->add(sample);
    return save_values(type, type.component->get(sample));
}

bool is_default(const Reflect::TypeInfo& type, const char* property, const void* object, const String& defaults)
{
    const YAML::Node now    = YAML::Load(save_values(type, object));
    const YAML::Node before = YAML::Load(defaults);
    if (!now[property] || !before[property])
    {
        return true;
    }
    return YAML::Dump(now[property]) == YAML::Dump(before[property]);
}

void reset_property(const Reflect::TypeInfo& type, const char* property, void* object, const String& defaults)
{
    const YAML::Node before = YAML::Load(defaults);
    if (before[property])
    {
        YAML::Node one;
        one[property] = before[property];
        load_values(type, object, YAML::Dump(one));
    }
}

bool PropertyFilter::shows_component(const String& title) const
{
    return str_icontains(title.c_str(), query.c_str());
}

bool PropertyFilter::shows_property(const String& component, const String& label, const String& category) const
{
    return shows_component(component) || str_icontains(label.c_str(), query.c_str()) ||
           (!category.empty() && str_icontains(category.c_str(), query.c_str()));
}

} // namespace Ignis

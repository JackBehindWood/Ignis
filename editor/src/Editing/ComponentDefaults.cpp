#include "edpch.h"
#include "Editing/ComponentDefaults.h"
#include "Editing/ComponentList.h"
#include "Editing/ScriptAssignment.h"
#include <Ignis/Reflection/Engine.gen.h>
#include "Utils/UIUtils.h"
#include <Ignis/Scene/Scene.h>
#include <yaml-cpp/yaml.h>

namespace Ignis
{

String default_values(const Reflect::TypeInfo& type, AssetID fallback_mesh)
{
    if (type.script)
    {
        const auto instance = type.script->create();
        return save_values(type, type.script->object(*instance));
    }
    Scene  blank;
    Entity sample = blank.create_entity("sample");
    type.component->add(sample);
    if (&type == &Reflect::TypeOf<MeshRendererComponent>::get())
    {
        sample.get_component<MeshRendererComponent>().mesh_id = fallback_mesh;
    }
    return save_values(type, type.component->get(sample));
}

Vector<String> changed_properties(const Reflect::TypeInfo& type, const void* object, const String& defaults)
{
    const YAML::Node now    = YAML::Load(save_values(type, object));
    const YAML::Node before = YAML::Load(defaults);
    Vector<String>   changed;
    for (const Reflect::Property& property : type.properties)
    {
        const YAML::Node value    = now[property.name];
        const YAML::Node original = before[property.name];
        if (value && original && YAML::Dump(value) != YAML::Dump(original))
        {
            changed.emplace_back(property.name);
        }
    }
    return changed;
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

bool PropertyFilter::shows_any(const String& component, const Reflect::TypeInfo& type) const
{
    return shows_component(component) ||
           std::any_of(type.properties.begin(), type.properties.end(),
                       [&](const Reflect::Property& property)
                       {
                           return Reflect::has_flag(property.flags, Reflect::PropertyFlags::Edit) &&
                                  shows_property(component, property_label(property),
                                                 property.meta.category ? property.meta.category : "");
                       });
}

bool PropertyFilter::shows_property(const String& component, const String& label, const String& category) const
{
    return shows_component(component) || str_icontains(label.c_str(), query.c_str()) ||
           (!category.empty() && str_icontains(category.c_str(), query.c_str()));
}

} // namespace Ignis

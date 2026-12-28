#include "edpch.h"
#include "Editing/ComponentList.h"
#include "Commands/ComponentStateCmd.h"
#include <Ignis/Reflection/Engine.gen.h>

namespace Ignis
{

using Reflect::Property;
using Reflect::TypeInfo;
using Reflect::ValueKind;

namespace
{

template <typename T>
bool is_type(const TypeInfo& type)
{
    return &type == &Reflect::TypeOf<T>::get();
}

} // namespace

String prettify(StringView name)
{
    String label;
    bool   upper = true;
    for (const char c : name)
    {
        if (c == '_')
        {
            label += ' ';
            upper = true;
            continue;
        }
        label += upper ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
        upper = false;
    }
    return label;
}

String property_label(const Reflect::Property& property)
{
    return property.meta.display_name ? String(property.meta.display_name) : prettify(property.name);
}

bool is_listed(const TypeInfo& type)
{
    return !is_type<IDComponent>(type) && !is_type<NameComponent>(type);
}

String component_title(const TypeInfo& type)
{
    if (type.meta.display_name)
    {
        return type.meta.display_name;
    }
    StringView name = type.name;
    if (name.ends_with("Component"))
    {
        name.remove_suffix(9);
    }
    String title;
    for (const char c : name)
    {
        if (std::isupper(static_cast<unsigned char>(c)) && !title.empty())
        {
            title += ' ';
        }
        title += c;
    }
    return title;
}

void add_component(Scene& scene, Entity entity, const TypeInfo& type, AssetID fallback_mesh,
                   CommandDispatcher& dispatcher)
{
    type.component->add(entity);
    if (is_type<MeshRendererComponent>(type))
    {
        entity.get_component<MeshRendererComponent>().mesh_id = fallback_mesh;
    }
    commit_component(dispatcher, scene, entity, type, NullOpt);
}

bool is_enabled(const TypeInfo& type, const Property& property, void* object)
{
    if (!property.meta.edit_if)
    {
        return true;
    }
    for (const Property& other : type.properties)
    {
        if (std::strcmp(other.name, property.meta.edit_if) == 0 && other.type().value == ValueKind::Bool)
        {
            return *static_cast<const bool*>(other.get(object));
        }
    }
    return true;
}

} // namespace Ignis

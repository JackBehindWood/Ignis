#pragma once

#include "Ignis/Reflection/Builtins.h"
#include "Ignis/Scene/Entity.h"
#include "Ignis/Scene/EntityRef.h"
#include "Ignis/Scene/SceneCamera.h"
#include "Ignis/Scene/ScriptableEntity.h"

namespace Ignis::Reflect
{

template <>
struct TypeOf<EntityRef>
{
    static const TypeInfo& get()
    {
        static const TypeInfo k_type = {
            .name = "EntityRef",
            .save =
                [](const TypeInfo&, const void* value, YAML::Emitter& out)
            {
                out << YAML::convert<uint64_t>::encode(static_cast<uint64_t>(static_cast<const EntityRef*>(value)->id));
            },
            .load =
                [](const TypeInfo&, void* value, const YAML::Node& node)
            {
                uint64_t number = 0;
                if (!decode_value(node, number))
                {
                    return false;
                }
                static_cast<EntityRef*>(value)->id = UUID(number);
                return true;
            },
        };
        return k_type;
    }
};

template <>
struct TypeOf<SceneCamera>
{
    static const TypeInfo& get()
    {
        static const TypeInfo k_type = {
            .name = "SceneCamera",
            .save = [](const TypeInfo&, const void* value, YAML::Emitter& out)
            { out << serialize_scene_camera(*static_cast<const SceneCamera*>(value)); },
            .load =
                [](const TypeInfo&, void* value, const YAML::Node& node)
            {
                if (!node.IsMap())
                {
                    return false;
                }
                try
                {
                    *static_cast<SceneCamera*>(value) = deserialize_scene_camera(node);
                    return true;
                }
                catch (const YAML::Exception&)
                {
                    return false;
                }
            },
        };
        return k_type;
    }
};

template <typename T>
const ComponentOps& component_ops()
{
    static_assert(!std::is_empty_v<T>, "EnTT stores no instance of an empty component");
    static const ComponentOps k_ops = []
    {
        ComponentOps ops{
            .add    = [](Entity& e) { e.add_component<T>(); },
            .remove = [](Entity& e) { e.remove_component<T>(); },
            .has    = [](const Entity& e) { return e.has_component<T>(); },
            .get    = [](Entity& e) -> void* { return &e.get_component<T>(); },
        };
        if constexpr (requires { T::k_reflect_key; })
        {
            ops.extra_key  = T::k_reflect_key;
            ops.save_extra = [](const void* component, YAML::Emitter& out)
            { T::reflect_save(*static_cast<const T*>(component), out); };
            ops.loaded = [](Entity& e, void* component, const YAML::Node& node)
            { T::reflect_loaded(e, *static_cast<T*>(component), node); };
        }
        return ops;
    }();
    return k_ops;
}

template <typename T>
TypeInfo make_component(const char* name, Span<const Property> properties, const char* renamed_from = nullptr)
{
    TypeInfo type  = make_struct<T>(name, properties, renamed_from);
    type.kind      = TypeKind::Component;
    type.component = &component_ops<T>();
    return type;
}

template <typename T>
TypeInfo make_script(const char* name, Span<const Property> properties, const char* renamed_from = nullptr)
{
    static const ScriptOps k_ops = {
        []() -> UniquePtr<ScriptableEntity> { return create_unique<T>(); },
        [](ScriptableEntity& script) -> void* { return static_cast<T*>(&script); },
    };
    TypeInfo type = make_struct<T>(name, properties, renamed_from);
    type.kind     = TypeKind::Script;
    type.script   = &k_ops;
    return type;
}

} // namespace Ignis::Reflect

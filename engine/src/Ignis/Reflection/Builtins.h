#pragma once

#include "Ignis/Core/UUID.h"
#include "Ignis/Reflection/Serialize.h"
#include "Ignis/Reflection/TypeRegistry.h"
#include "Ignis/Scene/YamlCodec.h"

namespace Ignis::Reflect
{

template <typename T>
bool decode_value(const YAML::Node& node, T& value)
{
    try
    {
        T decoded{};
        if (!YAML::convert<T>::decode(node, decoded))
        {
            return false;
        }
        value = std::move(decoded);
        return true;
    }
    catch (const YAML::Exception&)
    {
        return false;
    }
}

template <typename T>
TypeInfo make_value(const char* name, ValueKind kind)
{
    return {
        .name  = name,
        .value = kind,
        .save  = [](const TypeInfo&, const void* value, YAML::Emitter& out)
        { out << YAML::convert<T>::encode(*static_cast<const T*>(value)); },
        .load = [](const TypeInfo&, void* value, const YAML::Node& node)
        { return decode_value(node, *static_cast<T*>(value)); },
    };
}

template <typename E>
TypeInfo make_enum(const char* name, Span<const EnumEntry> entries, TypeMeta meta = {})
{
    static const EnumOps k_ops = {
        [](const void* value) { return static_cast<int64_t>(*static_cast<const E*>(value)); },
        [](void* value, int64_t number) { *static_cast<E*>(value) = static_cast<E>(number); },
    };
    return {
        .name        = name,
        .kind        = TypeKind::Enum,
        .meta        = meta,
        .entries     = entries,
        .enumeration = &k_ops,
        .save        = [](const TypeInfo& type, const void* value, YAML::Emitter& out)
        { out << YAML::convert<int64_t>::encode(type.enumeration->get(value)); },
        .load =
            [](const TypeInfo&, void* value, const YAML::Node& node)
        {
            int64_t number = 0;
            if (!decode_value(node, number))
            {
                return false;
            }
            *static_cast<E*>(value) = static_cast<E>(number);
            return true;
        },
    };
}

template <typename T>
const T& default_instance()
{
    static const T s_default{};
    return s_default;
}

template <typename T>
TypeInfo make_struct(const char* name, Span<const Property> properties, TypeMeta meta = {})
{
    return {
        .name           = name,
        .kind           = TypeKind::Struct,
        .meta           = meta,
        .properties     = properties,
        .default_object = &default_instance<T>(),
        .save =
            [](const TypeInfo& type, const void* value, YAML::Emitter& out)
        {
            out << YAML::BeginMap;
            save_fields(type, value, out);
            out << YAML::EndMap;
        },
        .load =
            [](const TypeInfo& type, void* value, const YAML::Node& node)
        {
            if (!node.IsMap())
            {
                return false;
            }
            load_fields(type, value, node);
            return true;
        },
    };
}

template <typename>
struct MemberTraits;

template <typename C, typename M>
struct MemberTraits<M C::*>
{
    using Owner = C;
    using Value = M;
};

template <auto Member>
Property make_property(const char* name, PropertyFlags flags, PropertyMeta meta)
{
    using Traits = MemberTraits<decltype(Member)>;
    return {
        name,
        flags,
        meta,
        &TypeOf<typename Traits::Value>::get,
        [](void* object) -> void* { return &(static_cast<typename Traits::Owner*>(object)->*Member); },
    };
}

#define IG_REFLECT_VALUE(Type, Name, Kind)                                                                             \
    template <>                                                                                                        \
    struct TypeOf<Type>                                                                                                \
    {                                                                                                                  \
        static const TypeInfo& get()                                                                                   \
        {                                                                                                              \
            static const TypeInfo k_type = make_value<Type>(Name, ValueKind::Kind);                                    \
            return k_type;                                                                                             \
        }                                                                                                              \
    }

IG_REFLECT_VALUE(bool, "bool", Bool);
IG_REFLECT_VALUE(int32_t, "int32", Int32);
IG_REFLECT_VALUE(uint32_t, "uint32", UInt32);
IG_REFLECT_VALUE(int64_t, "int64", Int64);
IG_REFLECT_VALUE(uint64_t, "uint64", UInt64);
IG_REFLECT_VALUE(float, "float", Float);
IG_REFLECT_VALUE(double, "double", Double);
IG_REFLECT_VALUE(String, "String", String);
IG_REFLECT_VALUE(Math::Vec2f, "Vec2f", Vec2);
IG_REFLECT_VALUE(Math::Vec3f, "Vec3f", Vec3);
IG_REFLECT_VALUE(Math::Vec4f, "Vec4f", Vec4);
IG_REFLECT_VALUE(Math::Quatf, "Quatf", Quat);
IG_REFLECT_VALUE(Math::LinearColour, "LinearColour", Colour);

#undef IG_REFLECT_VALUE

template <>
struct TypeOf<UUID>
{
    static const TypeInfo& get()
    {
        static const TypeInfo k_type = {
            .name  = "UUID",
            .value = ValueKind::Uuid,
            .save  = [](const TypeInfo&, const void* value, YAML::Emitter& out)
            { out << YAML::convert<uint64_t>::encode(static_cast<uint64_t>(*static_cast<const UUID*>(value))); },
            .load =
                [](const TypeInfo&, void* value, const YAML::Node& node)
            {
                uint64_t number = 0;
                if (!decode_value(node, number))
                {
                    return false;
                }
                *static_cast<UUID*>(value) = UUID(number);
                return true;
            },
        };
        return k_type;
    }
};

template <typename E>
struct TypeOf<Vector<E>>
{
    static_assert(!std::is_same_v<E, bool>, "Vector<bool> elements have no address");

    static const TypeInfo& get()
    {
        static const ArrayOps k_array = {
            &TypeOf<E>::get,
            [](const void* array) { return static_cast<const Vector<E>*>(array)->size(); },
            [](void* array, size_t index) -> void* { return &(*static_cast<Vector<E>*>(array))[index]; },
            [](void* array, size_t size) { static_cast<Vector<E>*>(array)->resize(size); },
        };
        static const TypeInfo k_type = {
            .name  = "Vector",
            .kind  = TypeKind::Array,
            .array = &k_array,
            .save =
                [](const TypeInfo&, const void* value, YAML::Emitter& out)
            {
                const TypeInfo& element = TypeOf<E>::get();
                out << YAML::BeginSeq;
                for (const E& item : *static_cast<const Vector<E>*>(value))
                {
                    element.save(element, &item, out);
                }
                out << YAML::EndSeq;
            },
            .load =
                [](const TypeInfo&, void* value, const YAML::Node& node)
            {
                if (!node.IsSequence())
                {
                    return false;
                }
                const TypeInfo& element = TypeOf<E>::get();
                Vector<E>       items(node.size());
                for (size_t i = 0; i < items.size(); ++i)
                {
                    if (!element.load(element, &items[i], node[i]))
                    {
                        return false;
                    }
                }
                *static_cast<Vector<E>*>(value) = std::move(items);
                return true;
            },
        };
        return k_type;
    }
};

} // namespace Ignis::Reflect

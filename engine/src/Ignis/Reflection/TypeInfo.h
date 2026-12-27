#pragma once

#include "Ignis/Asset/Asset.h"
#include "Ignis/Core/Base.h"
#include "Ignis/Foundation/Foundation.h"

namespace YAML
{
class Emitter;
class Node;
} // namespace YAML

namespace Ignis
{
class Entity;
class ScriptableEntity;
} // namespace Ignis

namespace Ignis::Reflect
{

struct TypeInfo;

template <typename T>
struct TypeOf;

enum class TypeKind : uint8_t
{
    Scalar,
    Enum,
    Struct,
    Array,
    Component,
    Script,
    Count,
};

// Which value a Scalar type holds.
enum class ValueKind : uint8_t
{
    None,
    Bool,
    Int32,
    UInt32,
    Int64,
    UInt64,
    Float,
    Double,
    String,
    Vec2,
    Vec3,
    Vec4,
    Quat,
    Colour,
    Uuid,
    EntityRef,
    Camera,
};

enum class PropertyFlags : uint8_t
{
    None     = 0,
    Edit     = BIT(0),
    Save     = BIT(1),
    ReadOnly = BIT(2),
};

constexpr PropertyFlags operator|(PropertyFlags a, PropertyFlags b)
{
    return static_cast<PropertyFlags>(static_cast<uint8_t>(a) | static_cast<uint8_t>(b));
}

constexpr bool has_flag(PropertyFlags flags, PropertyFlags flag)
{
    return (static_cast<uint8_t>(flags) & static_cast<uint8_t>(flag)) != 0;
}

enum class WidgetHint : uint8_t
{
    Default,
    Colour,
    Angle,
};

// Member order is the order IHT writes designated initializers in.
struct PropertyMeta
{
    const char*     display_name = nullptr;
    const char*     category     = nullptr;
    const char*     tooltip      = nullptr;
    Optional<float> min          = NullOpt;
    Optional<float> max          = NullOpt;
    Optional<float> step         = NullOpt;
    WidgetHint      widget       = WidgetHint::Default;
    AssetType       asset_type   = AssetType::None;
    const char*     edit_if      = nullptr;
    const char*     renamed_from = nullptr;
};

// Member order is the order IHT writes designated initializers in.
struct TypeMeta
{
    const char* display_name = nullptr;
    const char* category     = nullptr;
    const char* renamed_from = nullptr;
};

struct Property
{
    const char*   name;
    PropertyFlags flags;
    PropertyMeta  meta;
    const TypeInfo& (*type)();
    void* (*get)(void* object);
};

struct EnumEntry
{
    const char* name;
    int64_t     value;
};

struct EnumOps
{
    int64_t (*get)(const void* value);
    void (*set)(void* value, int64_t number);
};

struct ArrayOps
{
    const TypeInfo& (*element)();
    size_t (*size)(const void* array);
    void* (*at)(void* array, size_t index);
    void (*resize)(void* array, size_t size);
};

struct ComponentOps
{
    void (*add)(Entity& entity);
    void (*remove)(Entity& entity);
    bool (*has)(const Entity& entity);
    void* (*get)(Entity& entity);
    // Optional: state a component saves under `extra_key` that is not a plain field.
    const char* extra_key;
    void (*save_extra)(const void* component, YAML::Emitter& out);
    void (*loaded)(void* component, const YAML::Node& node);
};

struct ScriptOps
{
    UniquePtr<ScriptableEntity> (*create)();
    void* (*object)(ScriptableEntity& script);
};

struct TypeInfo
{
    const char* name  = nullptr;
    TypeKind    kind  = TypeKind::Scalar;
    ValueKind   value = ValueKind::None;
    TypeMeta    meta{};

    Span<const Property>  properties{};
    Span<const EnumEntry> entries{};

    const EnumOps*      enumeration    = nullptr;
    const ArrayOps*     array          = nullptr;
    const ComponentOps* component      = nullptr;
    const ScriptOps*    script         = nullptr;
    const void*         default_object = nullptr;

    void (*save)(const TypeInfo& type, const void* value, YAML::Emitter& out) = nullptr;
    // Returns false and leaves the value alone when the node does not hold one.
    bool (*load)(const TypeInfo& type, void* value, const YAML::Node& node) = nullptr;
};

} // namespace Ignis::Reflect

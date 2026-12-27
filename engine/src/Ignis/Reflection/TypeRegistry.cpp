#include "igpch.h"
#include "Ignis/Reflection/TypeRegistry.h"

namespace Ignis::Reflect
{

namespace
{

struct Entry
{
    const TypeInfo* type;
    ModuleId        module;
};

struct Registry
{
    Vector<Entry>           entries;
    Vector<const TypeInfo*> by_kind[static_cast<size_t>(TypeKind::Count)];
};

Registry& registry()
{
    static Registry s_registry;
    return s_registry;
}

Vector<const TypeInfo*>& bucket(TypeKind kind)
{
    return registry().by_kind[static_cast<size_t>(kind)];
}

} // namespace

void TypeRegistry::add(const TypeInfo& type, ModuleId module)
{
    if (const TypeInfo* existing = find(type.name, type.kind))
    {
        if (existing != &type)
        {
            IG_CORE_ERROR("TypeRegistry: '{}' is registered twice", type.name);
        }
        return;
    }
    registry().entries.push_back({&type, module});
    bucket(type.kind).push_back(&type);
}

void TypeRegistry::remove_module(ModuleId module)
{
    auto& entries = registry().entries;
    for (const Entry& entry : entries)
    {
        if (entry.module == module)
        {
            std::erase(bucket(entry.type->kind), entry.type);
        }
    }
    std::erase_if(entries, [module](const Entry& entry) { return entry.module == module; });
}

const TypeInfo* TypeRegistry::find(StringView name, TypeKind kind)
{
    for (const TypeInfo* type : bucket(kind))
    {
        if (name == type->name)
        {
            return type;
        }
    }
    for (const TypeInfo* type : bucket(kind))
    {
        if (type->meta.renamed_from && name == type->meta.renamed_from)
        {
            return type;
        }
    }
    return nullptr;
}

const Vector<const TypeInfo*>& TypeRegistry::of_kind(TypeKind kind)
{
    return bucket(kind);
}

} // namespace Ignis::Reflect

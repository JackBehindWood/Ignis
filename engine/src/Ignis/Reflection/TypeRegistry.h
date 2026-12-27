#pragma once

#include "Ignis/Reflection/TypeInfo.h"

namespace Ignis::Reflect
{

enum class ModuleId : uint8_t
{
    Engine,
    Project,
};

// Holds pointers into the registering module, which must call remove_module before it unloads.
class TypeRegistry
{
public:
    static void            add(const TypeInfo& type, ModuleId module = ModuleId::Engine);
    static void            remove_module(ModuleId module);
    static const TypeInfo* find(StringView name, TypeKind kind);
    // In registration order, which is the order components are saved in.
    static const Vector<const TypeInfo*>& of_kind(TypeKind kind);
};

} // namespace Ignis::Reflect

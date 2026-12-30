#pragma once

#include <Ignis/Foundation/TypeHash.h>
#include "RenderModule.h"
#include "Roles.h"

namespace Ignis
{

struct RenderModuleId
{
    uint32_t value = UINT32_MAX;

    bool is_valid() const
    {
        return value != UINT32_MAX;
    }
    bool operator==(const RenderModuleId&) const = default;
};

struct RenderRoleId
{
    uint32_t value = UINT32_MAX;

    bool operator==(const RenderRoleId&) const = default;
};

template <typename T>
concept RenderModuleType = std::derived_from<T, RenderModule> && std::default_initializable<T> && requires {
    { T::k_name } -> std::convertible_to<StringView>;
};

class ModuleRegistry
{
public:
    template <RenderModuleType T>
    RenderModuleId add()
    {
        Entry entry;
        entry.type     = type_hash<T>();
        entry.name     = String(StringView(T::k_name));
        entry.provides = roles(typename T::Provides{});
        entry.after    = roles(typename T::After{});
        entry.module   = create_unique<T>();
        return insert(std::move(entry));
    }
    void remove(RenderModuleId id);

    template <RenderModuleType T>
    RenderModuleId find() const
    {
        return find(type_hash<T>());
    }

    template <typename Role>
    RenderRoleId role()
    {
        RoleEntry entry;
        entry.type = type_hash<Role>();
        if constexpr (requires { Role::k_shader; })
        {
            entry.shader = &Role::k_shader;
        }
        return insert(entry);
    }

    RenderModule& get(RenderModuleId id) const;
    const String& name(RenderModuleId id) const
    {
        return m_modules[id.value].name;
    }
    // The module that declares a debug view, enabled or not; invalid for the core's own.
    RenderModuleId debug_view_owner(uint32_t mode) const;
    // As its enabled owner declares it; none otherwise.
    const DebugView* debug_view(uint32_t mode) const;
    // Every registered module, each after the providers of the roles it follows.
    const Vector<RenderModuleId>& order() const
    {
        return m_order;
    }

    void set_enabled(RenderModuleId id, bool enabled);
    bool is_enabled(RenderModuleId id) const;
    // Prefers this module for every role it provides.
    void select(RenderModuleId id);
    // The one enabled module that answers for the role; invalid when the stand-in does.
    RenderModuleId provider(RenderRoleId role) const;
    // Whether any enabled module answers for the role.
    template <typename Role>
    bool is_provided() const
    {
        for (uint32_t i = 0; i < m_roles.size(); ++i)
        {
            if (m_roles[i].type == type_hash<Role>())
            {
                return provider({i}).is_valid();
            }
        }
        return false;
    }

    // The defines the shader cache composes shaders from: the file answering each slot header, which is the
    // provider's shaders/<name>/<header> or the stand-in, and the registers handed to each role.
    Vector<Pair<String, String>> composition(const Path& shader_root) const;

private:
    struct Entry
    {
        uint32_t                type = 0;
        String                  name;
        Vector<RenderRoleId>    provides;
        Vector<RenderRoleId>    after;
        UniquePtr<RenderModule> module; // empty once removed, so that ids stay what they were
        bool                    enabled = true;
    };

    struct RoleEntry
    {
        uint32_t          type     = 0;
        const RoleShader* shader   = nullptr;
        RenderModuleId    selected = {};
    };

    template <typename... Roles>
    Vector<RenderRoleId> roles(TypeList<Roles...>)
    {
        return {role<Roles>()...};
    }

    RenderModuleId insert(Entry entry);
    RenderRoleId   insert(const RoleEntry& entry);
    RenderModuleId find(uint32_t type) const;
    void           sort();

    Vector<Entry>          m_modules;
    Vector<RoleEntry>      m_roles;
    Vector<RenderModuleId> m_order;
};

} // namespace Ignis

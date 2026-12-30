#include "igpch.h"
#include "ModuleRegistry.h"
#include <Ignis/Rendering/Shaders/ShaderCompiler.h>

namespace Ignis
{

namespace
{

constexpr uint32_t k_first_texture = 32;
constexpr uint32_t k_last_texture  = 127;
// The buffer spaces the core's own bindings leave free.
constexpr uint32_t k_buffer_spaces[] = {4, 5, 6, 7, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26};

bool contains(const Vector<RenderRoleId>& roles, RenderRoleId role)
{
    return std::find(roles.begin(), roles.end(), role) != roles.end();
}

} // namespace

RenderModuleId ModuleRegistry::insert(Entry entry)
{
    IG_CORE_ASSERT(!find(entry.type).is_valid(), "ModuleRegistry: module added twice");
    const RenderModuleId id{static_cast<uint32_t>(m_modules.size())};
    m_modules.push_back(std::move(entry));
    sort();
    return id;
}

RenderRoleId ModuleRegistry::insert(const RoleEntry& entry)
{
    for (uint32_t i = 0; i < m_roles.size(); ++i)
    {
        if (m_roles[i].type == entry.type)
        {
            return {i};
        }
    }
    m_roles.push_back(entry);
    return {static_cast<uint32_t>(m_roles.size() - 1)};
}

void ModuleRegistry::remove(RenderModuleId id)
{
    IG_CORE_ASSERT(id.value < m_modules.size() && m_modules[id.value].module, "ModuleRegistry: no such module");
    Entry& entry = m_modules[id.value];
    entry.module.reset();
    entry.type = 0;
    for (RoleEntry& role : m_roles)
    {
        if (role.selected == id)
        {
            role.selected = {};
        }
    }
    sort();
}

RenderModuleId ModuleRegistry::find(uint32_t type) const
{
    for (uint32_t i = 0; i < m_modules.size(); ++i)
    {
        if (m_modules[i].module && m_modules[i].type == type)
        {
            return {i};
        }
    }
    return {};
}

RenderModule& ModuleRegistry::get(RenderModuleId id) const
{
    IG_CORE_ASSERT(id.value < m_modules.size() && m_modules[id.value].module, "ModuleRegistry: no such module");
    return *m_modules[id.value].module;
}

RenderModuleId ModuleRegistry::debug_view_owner(uint32_t mode) const
{
    for (const RenderModuleId id : m_order)
    {
        for (const DebugView& view : m_modules[id.value].module->debug_views())
        {
            if (view.mode == mode)
            {
                return id;
            }
        }
    }
    return {};
}

const DebugView* ModuleRegistry::debug_view(uint32_t mode) const
{
    const RenderModuleId owner = debug_view_owner(mode);
    if (!owner.is_valid() || !m_modules[owner.value].enabled)
    {
        return nullptr;
    }
    for (const DebugView& view : m_modules[owner.value].module->debug_views())
    {
        if (view.mode == mode)
        {
            return &view;
        }
    }
    return nullptr;
}

void ModuleRegistry::set_enabled(RenderModuleId id, bool enabled)
{
    m_modules[id.value].enabled = enabled;
}

bool ModuleRegistry::is_enabled(RenderModuleId id) const
{
    return m_modules[id.value].enabled;
}

void ModuleRegistry::select(RenderModuleId id)
{
    for (RenderRoleId role : m_modules[id.value].provides)
    {
        m_roles[role.value].selected = id;
    }
}

RenderModuleId ModuleRegistry::provider(RenderRoleId role) const
{
    const auto answers = [&](RenderModuleId id)
    {
        const Entry& entry = m_modules[id.value];
        return entry.module && entry.enabled && contains(entry.provides, role);
    };
    const RenderModuleId selected = m_roles[role.value].selected;
    if (selected.is_valid() && answers(selected))
    {
        return selected;
    }
    // Without a choice the first name wins, whatever order the modules were added in.
    RenderModuleId found;
    for (RenderModuleId id : m_order)
    {
        if (answers(id) && (!found.is_valid() || m_modules[id.value].name < m_modules[found.value].name))
        {
            found = id;
        }
    }
    return found;
}

void ModuleRegistry::sort()
{
    Vector<RenderModuleId> waiting;
    for (uint32_t i = 0; i < m_modules.size(); ++i)
    {
        if (m_modules[i].module)
        {
            waiting.push_back({i});
        }
    }
    std::sort(waiting.begin(), waiting.end(),
              [&](RenderModuleId a, RenderModuleId b) { return m_modules[a.value].name < m_modules[b.value].name; });

    const auto is_waiting_for = [&](RenderModuleId id)
    {
        const Vector<RenderRoleId>& after = m_modules[id.value].after;
        return std::any_of(waiting.begin(), waiting.end(),
                           [&](RenderModuleId other)
                           {
                               const Vector<RenderRoleId>& provides = m_modules[other.value].provides;
                               return other != id && std::any_of(provides.begin(), provides.end(),
                                                                 [&](RenderRoleId r) { return contains(after, r); });
                           });
    };

    m_order.clear();
    while (!waiting.empty())
    {
        const auto next =
            std::find_if(waiting.begin(), waiting.end(), [&](RenderModuleId id) { return !is_waiting_for(id); });
        IG_CORE_ASSERT(next != waiting.end(), "ModuleRegistry: modules follow each other in a circle");
        m_order.push_back(*next);
        waiting.erase(next);
    }
}

Vector<Pair<String, String>> ModuleRegistry::composition(const Path& shader_root) const
{
    Vector<uint32_t> slotted;
    for (uint32_t i = 0; i < m_roles.size(); ++i)
    {
        if (m_roles[i].shader)
        {
            slotted.push_back(i);
        }
    }
    std::sort(slotted.begin(), slotted.end(), [&](uint32_t a, uint32_t b)
              { return StringView(m_roles[a].shader->header) < StringView(m_roles[b].shader->header); });

    Vector<Pair<String, String>> defines;
    uint32_t                     texture = k_first_texture;
    size_t                       space   = 0;
    for (uint32_t i : slotted)
    {
        const RoleShader&    shader = *m_roles[i].shader;
        const RenderModuleId module = provider({i});
        Path                 folder = "slots";
        if (module.is_valid())
        {
            const Path own = m_modules[module.value].module->shader_dir();
            folder         = own.empty() ? Path("modules") / m_modules[module.value].name : own;
        }
        defines.push_back(
            {String(k_include_define) + "slots/" + shader.header, (shader_root / folder / shader.header).string()});

        String prefix = "IG_" + Path(shader.header).stem().string();
        std::transform(prefix.begin(), prefix.end(), prefix.begin(), [](unsigned char c) { return std::toupper(c); });
        for (uint32_t t = 0; t < shader.textures; ++t)
        {
            IG_CORE_ASSERT(texture <= k_last_texture, "ModuleRegistry: out of texture registers");
            defines.push_back({prefix + "_T" + std::to_string(t), "t" + std::to_string(texture++)});
        }
        for (uint32_t b = 0; b < shader.buffers; ++b)
        {
            IG_CORE_ASSERT(space < std::size(k_buffer_spaces), "ModuleRegistry: out of buffer spaces");
            defines.push_back(
                {prefix + "_SPACE" + std::to_string(b), "space" + std::to_string(k_buffer_spaces[space++])});
        }
    }
    return defines;
}

} // namespace Ignis

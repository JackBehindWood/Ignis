#include <Ignis.h>
#include "Commands/MenuRegistry.h"

namespace Ignis
{

void MenuRegistry::add(StringView menu, StringView section, ActionID action)
{
    section_of(menu, section).entries.push_back({.action = action});
}

void MenuRegistry::add_submenu(StringView menu, StringView section, StringView submenu, const char* label)
{
    section_of(menu, section).entries.push_back({.submenu = String(submenu), .label = label});
}

const Menu* MenuRegistry::find(StringView menu) const
{
    for (const Menu& candidate : m_menus)
    {
        if (candidate.name == menu)
        {
            return &candidate;
        }
    }
    return nullptr;
}

MenuSection& MenuRegistry::section_of(StringView menu, StringView section)
{
    Menu* target = const_cast<Menu*>(find(menu));
    if (!target)
    {
        target = &m_menus.emplace_back(Menu{.name = String(menu)});
    }
    for (MenuSection& candidate : target->sections)
    {
        if (candidate.name == section)
        {
            return candidate;
        }
    }
    return target->sections.emplace_back(MenuSection{.name = String(section)});
}

} // namespace Ignis

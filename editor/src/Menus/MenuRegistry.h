#pragma once

#include <Ignis/Foundation/Foundation.h>
#include <Ignis/Input/InputTypes.h>

namespace Ignis
{

// An action, or a submenu when `submenu` is set.
struct MenuEntry
{
    ActionID    action{};
    String      submenu;
    const char* label = nullptr;
};

struct MenuSection
{
    String            name;
    Vector<MenuEntry> entries;
};

struct Menu
{
    String              name;
    Vector<MenuSection> sections;
};

// Menu bar and context menus as named lists, so adding an entry needs no drawing code.
class MenuRegistry
{
public:
    void add(StringView menu, StringView section, ActionID action);
    void add_submenu(StringView menu, StringView section, StringView submenu, const char* label);

    const Menu* find(StringView menu) const;

    const Vector<Menu>& menus() const
    {
        return m_menus;
    }

private:
    MenuSection& section_of(StringView menu, StringView section);

    Vector<Menu> m_menus;
};

} // namespace Ignis

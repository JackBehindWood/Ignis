#include <doctest/doctest.h>

#include <Ignis.h>

#include "Commands/EditorActions.h"
#include "Commands/EditorMenus.h"

using namespace Ignis;

TEST_CASE("menu sections and entries keep registration order")
{
    MenuRegistry menus;
    menus.add("M", "b", action_id("1"));
    menus.add("M", "a", action_id("2"));
    menus.add("M", "b", action_id("3"));
    menus.add_submenu("M", "a", "M/Sub", "Sub");

    const Menu* menu = menus.find("M");
    REQUIRE(menu);
    REQUIRE(menu->sections.size() == 2);
    CHECK(menu->sections[0].name == "b");
    CHECK(menu->sections[0].entries[1].action == action_id("3"));
    CHECK(menu->sections[1].entries[1].submenu == "M/Sub");
    CHECK_FALSE(menus.find("Missing"));
}

TEST_CASE("every submenu of the editor menus exists")
{
    MenuRegistry menus;
    register_editor_menus(menus);
    for (const Menu& menu : menus.menus())
    {
        for (const MenuSection& section : menu.sections)
        {
            for (const MenuEntry& entry : section.entries)
            {
                if (!entry.submenu.empty())
                {
                    CHECK(menus.find(entry.submenu));
                }
            }
        }
    }
}

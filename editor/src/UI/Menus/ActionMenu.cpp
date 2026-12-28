#include "edpch.h"
#include "UI/Menus/ActionMenu.h"

#ifdef ENGINE_IMGUI
namespace Ignis
{

void action_menu_item(const ActionRegistry& actions, ActionID id)
{
    const Action* action = actions.find(id);
    if (!action)
    {
        return;
    }
    const FixedInputString<32> shortcut = chord_label(actions.chord(*action));
    if (ImGui::MenuItem(action->label, shortcut.empty() ? nullptr : shortcut.c_str(),
                        action->checked && action->checked(), actions.can_run(id)))
    {
        actions.run(id);
    }
}

void draw_menu(const MenuRegistry& menus, const ActionRegistry& actions, StringView name)
{
    const Menu* menu = menus.find(name);
    if (!menu)
    {
        return;
    }
    for (const MenuSection& section : menu->sections)
    {
        if (&section != &menu->sections.front())
        {
            ImGui::Separator();
        }
        for (const MenuEntry& entry : section.entries)
        {
            if (entry.submenu.empty())
            {
                action_menu_item(actions, entry.action);
            }
            else if (ImGui::BeginMenu(entry.label))
            {
                draw_menu(menus, actions, entry.submenu);
                ImGui::EndMenu();
            }
        }
    }
}

} // namespace Ignis
#endif

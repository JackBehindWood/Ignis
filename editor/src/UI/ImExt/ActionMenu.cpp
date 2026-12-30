#include "edpch.h"
#include "UI/ImExt/ActionMenu.h"
#include "UI/ImExt/Widgets.h"

#ifdef ENGINE_IMGUI
namespace Ignis
{

void action_menu_item(const ActionRegistry& actions, ActionID id, const char* label)
{
    const Action* action = actions.find(id);
    if (!action)
    {
        return;
    }
    const FixedInputString<32> shortcut = chord_label(actions.chord(*action));
    if (ImGui::MenuItem(label ? label : action->label, shortcut.empty() ? nullptr : shortcut.c_str(),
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
    // A menu with any icon keeps a column for them, so its labels line up.
    bool iconed = false;
    for (const MenuSection& section : menu->sections)
    {
        for (const MenuEntry& entry : section.entries)
        {
            iconed |= entry.icon.has_value();
        }
    }
    for (const MenuSection& section : menu->sections)
    {
        if (&section != &menu->sections.front())
        {
            ImGui::Separator();
        }
        for (const MenuEntry& entry : section.entries)
        {
            const Action* action = entry.submenu.empty() ? actions.find(entry.action) : nullptr;
            if (entry.submenu.empty() && !action)
            {
                continue;
            }
            const char* own   = entry.label ? entry.label : action->label;
            String      label = iconed ? "      " + String(own) : String(own);
            // Kept from before the item, which leaves another window current once its submenu is open.
            ImDrawList*  draw   = ImGui::GetWindowDrawList();
            const ImVec2 at     = ImGui::GetCursorScreenPos();
            const float  size   = ImGui::GetFontSize();
            const ImU32  colour = ImGui::GetColorU32(ImGuiCol_Text);
            const auto   icon   = [&]
            {
                if (entry.icon)
                {
                    ImExt::DrawIcon(draw, *entry.icon, {at.x + size * 0.6f, at.y + size * 0.5f}, size * 0.55f, colour);
                }
            };
            if (entry.submenu.empty())
            {
                action_menu_item(actions, entry.action, label.c_str());
                icon();
            }
            else
            {
                const bool open = ImGui::BeginMenu(label.c_str());
                icon();
                if (open)
                {
                    draw_menu(menus, actions, entry.submenu);
                    ImGui::EndMenu();
                }
            }
        }
    }
}

} // namespace Ignis
#endif

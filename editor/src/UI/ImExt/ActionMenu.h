#pragma once

#include "Commands/ActionRegistry.h"
#include "Commands/MenuRegistry.h"

namespace Ignis
{

// A menu item with the action's label, shortcut, enabled state and check mark.
void action_menu_item(const ActionRegistry& actions, ActionID id, const char* label = nullptr);

// The named menu's sections, separated, with its submenus. Unknown actions are left out.
void draw_menu(const MenuRegistry& menus, const ActionRegistry& actions, StringView name);

} // namespace Ignis

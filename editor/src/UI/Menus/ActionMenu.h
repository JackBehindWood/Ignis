#pragma once

#include "Actions/ActionRegistry.h"

namespace Ignis
{

// A menu item with the action's label, shortcut, enabled state and check mark.
void action_menu_item(const ActionRegistry& actions, ActionID id);

} // namespace Ignis

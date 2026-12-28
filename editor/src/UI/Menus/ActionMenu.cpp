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
    const FixedInputString<32> shortcut = chord_label(action->default_chord);
    if (ImGui::MenuItem(action->label, shortcut.empty() ? nullptr : shortcut.c_str(),
                        action->checked && action->checked(), actions.can_run(id)))
    {
        actions.run(id);
    }
}

} // namespace Ignis
#endif

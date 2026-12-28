#include <Ignis.h>
#include "Commands/ShortcutRouter.h"

namespace Ignis
{

void ShortcutRouter::reset_scopes()
{
    m_suspended = false;
    for (bool& active : m_active)
    {
        active = false;
    }
}

void ShortcutRouter::set_active(ActionScope scope, bool active)
{
    m_active[static_cast<size_t>(scope)] = active;
}

void ShortcutRouter::key_pressed(KeyChord chord, bool repeat)
{
    if (!m_suspended)
    {
        m_pressed.push_back({chord, repeat});
    }
}

void ShortcutRouter::dispatch()
{
    const Vector<Press> pressed = std::move(m_pressed);
    m_pressed.clear();

    for (const Press& press : pressed)
    {
        const ActionRegistry::Entry* match = nullptr;
        for (const ActionRegistry::Entry& entry : m_actions.entries())
        {
            const ActionScope scope  = entry.action.scope;
            const bool        active = scope == ActionScope::Global || m_active[static_cast<size_t>(scope)];
            if (active && m_actions.chord(entry.action) == press.chord && (!match || scope < match->action.scope))
            {
                match = &entry;
            }
        }
        if (match && (!press.repeat || match->action.repeat))
        {
            m_actions.run(match->id);
        }
    }
}

} // namespace Ignis

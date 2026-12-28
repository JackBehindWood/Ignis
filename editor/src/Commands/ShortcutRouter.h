#pragma once

#include "Commands/ActionRegistry.h"

namespace Ignis
{

// Turns key presses into actions. The UI says which panel scopes are focused or hovered; Global always is.
class ShortcutRouter
{
public:
    explicit ShortcutRouter(const ActionRegistry& actions)
        : m_actions(actions)
    {
    }

    void reset_scopes();
    void set_active(ActionScope scope, bool active);

    // While the UI reads a new chord, presses are not shortcuts.
    void suspend()
    {
        m_suspended = true;
    }

    void key_pressed(KeyChord chord, bool repeat);
    // Runs what was pressed since the last call.
    void dispatch();

private:
    struct Press
    {
        KeyChord chord;
        bool     repeat;
    };

    const ActionRegistry& m_actions;
    Vector<Press>         m_pressed;
    bool                  m_suspended                                       = false;
    bool                  m_active[static_cast<size_t>(ActionScope::Count)] = {};
};

} // namespace Ignis

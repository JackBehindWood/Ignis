#pragma once

#include <Ignis/Foundation/Foundation.h>
#include "Actions/KeyChord.h"

namespace Ignis
{

// Where an action's shortcut applies. Panels come first when two scopes bind the same chord.
enum class ActionScope : uint8_t
{
    SceneTree,
    AssetBrowser,
    Viewport,
    Global,
    Count
};

struct Action
{
    const char*      name; // stable, such as "Scene.Save"
    const char*      label;
    ActionScope      scope = ActionScope::Global;
    KeyChord         default_chord{};
    Function<void()> run;
    Function<bool()> enabled{}; // empty: always
    Function<bool()> checked{}; // empty: no check mark
    bool             repeat = false;
};

// Every command of the editor, once. Menus, shortcuts and buttons all run it from here.
class ActionRegistry
{
public:
    struct Entry
    {
        ActionID    id;
        const void* owner;
        Action      action;
    };

    void add(const void* owner, Action action);
    void remove(const void* owner);

    // False when the action is unknown or disabled.
    bool          run(ActionID id) const;
    bool          can_run(ActionID id) const;
    const Action* find(ActionID id) const;

    const Vector<Entry>& entries() const
    {
        return m_entries;
    }

private:
    Vector<Entry> m_entries;
};

} // namespace Ignis

#include <Ignis.h>
#include "Commands/ActionRegistry.h"

namespace Ignis
{

void ActionRegistry::add(const void* owner, Action action)
{
    const ActionID id = action_id(action.name);
    IG_ASSERT(!find(id), "Action name registered twice");
    m_entries.push_back({id, owner, std::move(action)});
}

void ActionRegistry::remove(const void* owner)
{
    std::erase_if(m_entries, [owner](const Entry& entry) { return entry.owner == owner; });
}

const Action* ActionRegistry::find(ActionID id) const
{
    for (const Entry& entry : m_entries)
    {
        if (entry.id == id)
        {
            return &entry.action;
        }
    }
    return nullptr;
}

bool ActionRegistry::can_run(ActionID id) const
{
    const Action* action = find(id);
    return action && (!action->enabled || action->enabled());
}

bool ActionRegistry::run(ActionID id) const
{
    if (!can_run(id))
    {
        return false;
    }
    // Copied, because running may add or remove actions.
    const Function<void()> run = find(id)->run;
    run();
    return true;
}

Vector<const Action*> ActionRegistry::conflicts(const Action& action, KeyChord chord) const
{
    Vector<const Action*> result;
    for (const Entry& entry : m_entries)
    {
        const Action& other = entry.action;
        const bool    overlap =
            other.scope == action.scope || other.scope == ActionScope::Global || action.scope == ActionScope::Global;
        if (&other != &action && chord && overlap && this->chord(other) == chord)
        {
            result.push_back(&other);
        }
    }
    return result;
}

} // namespace Ignis

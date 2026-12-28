#include <Ignis.h>
#include "Commands/ActionSearch.h"

#include <algorithm>
#include "Utils/UIUtils.h"

namespace Ignis
{

Vector<const Action*> search_actions(const ActionRegistry& actions, const char* query)
{
    Vector<const Action*> found;
    for (const ActionRegistry::Entry& entry : actions.entries())
    {
        if (str_icontains(entry.action.label, query) || str_icontains(entry.action.name, query))
        {
            found.push_back(&entry.action);
        }
    }
    std::stable_partition(found.begin(), found.end(),
                          [](const Action* action) { return !action->enabled || action->enabled(); });
    return found;
}

} // namespace Ignis

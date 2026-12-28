#pragma once

#include "Commands/ActionRegistry.h"

namespace Ignis
{

// Actions whose label or name contains the query, those that can run first.
Vector<const Action*> search_actions(const ActionRegistry& actions, const char* query);

} // namespace Ignis

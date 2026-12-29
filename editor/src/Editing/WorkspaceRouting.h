#pragma once

#include <Ignis/Foundation/Foundation.h>
#include "Editing/PanelId.h"

namespace Ignis
{

struct WorkspacePanels
{
    uint32_t            id;
    Span<const PanelId> panels;
};

// The workspace to be in to see a panel: the active one if it lists it, else the first that does. A panel no
// workspace lists floats over whichever is active.
inline uint32_t workspace_showing(Span<const WorkspacePanels> workspaces, uint32_t active, PanelId panel)
{
    uint32_t first = active;
    bool     found = false;
    for (const WorkspacePanels& workspace : workspaces)
    {
        if (std::find(workspace.panels.begin(), workspace.panels.end(), panel) == workspace.panels.end())
        {
            continue;
        }
        if (workspace.id == active)
        {
            return active;
        }
        if (!found)
        {
            first = workspace.id;
            found = true;
        }
    }
    return first;
}

// A window can be docked in one place only, so a panel shown by several workspaces is one window in each. The first
// workspace keeps the bare title, which saved layouts know.
inline String panel_window_name(const char* title, uint32_t workspace)
{
    return workspace == 1 ? String(title) : String(title) + "###" + title + "@" + std::to_string(workspace);
}

} // namespace Ignis

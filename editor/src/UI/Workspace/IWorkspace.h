#pragma once

#include "WorkspaceDefinition.h"

namespace Ignis
{

// An arrangement of panels and its menu bar. The panels themselves belong to the WorkspaceManager.
class IWorkspace
{
public:
    virtual ~IWorkspace() = default;

    virtual const WorkspaceDefinition& definition() const = 0;
    virtual void                       draw_menu_bar()    = 0;
};

} // namespace Ignis

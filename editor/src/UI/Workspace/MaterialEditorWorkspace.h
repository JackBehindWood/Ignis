#pragma once

#include "UI/Workspace/IWorkspace.h"
#include "UI/Workspace/SceneEditorWorkspace.h"

namespace Ignis
{

// Materials on the left, a live preview in the middle, their properties on the right.
class MaterialEditorWorkspace : public IWorkspace
{
public:
    static constexpr WorkspaceId k_id = 2;

    // The menu bar is the scene editor's.
    explicit MaterialEditorWorkspace(SceneEditorWorkspace& menus);

    const WorkspaceDefinition& definition() const override
    {
        return m_def;
    }
    void draw_menu_bar() override
    {
        m_menus.draw_menu_bar();
    }

private:
    SceneEditorWorkspace& m_menus;
    WorkspaceDefinition   m_def;
};

} // namespace Ignis

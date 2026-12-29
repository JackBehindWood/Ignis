#pragma once

#include "UI/Workspace/IWorkspace.h"
#include "UI/Workspace/PanelRegistry.h"
#include "Editing/SceneEditorContext.h"

namespace Ignis
{

class SceneEditorWorkspace : public IWorkspace
{
public:
    SceneEditorWorkspace(SceneEditorContext& context, PanelRegistry& registry);

    const WorkspaceDefinition& definition() const override
    {
        return m_def;
    }
    void draw_menu_bar() override;
    void draw_compile_screen();

private:
    static WorkspaceDefinition make_definition();

    const PanelRegistry* m_registry = nullptr;
    WorkspaceDefinition  m_def;
    SceneEditorContext&  m_data;
};

} // namespace Ignis

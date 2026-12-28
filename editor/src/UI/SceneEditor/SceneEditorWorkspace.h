#pragma once

#include "../Workspace/IWorkspace.h"
#include "../Panels/PanelRegistry.h"
#include "Workspace/SceneEditorContext.h"

namespace Ignis
{

class SceneEditorWorkspace : public WorkspaceBase
{
public:
    SceneEditorWorkspace(SceneEditorContext& context, PanelRegistry& registry);
    ~SceneEditorWorkspace();

    const WorkspaceDefinition& definition() const override
    {
        return m_def;
    }
    void draw_menu_bar() override;
    void draw_compile_screen();

    bool has_pending_resize() const override;
    void flush_resize() override;

private:
    static WorkspaceDefinition make_definition(PanelRegistry& registry);

    const PanelRegistry* m_registry = nullptr;
    WorkspaceDefinition  m_def;
    SceneEditorContext&  m_data;
    InputContext         m_viewport_ctx;
};

} // namespace Ignis

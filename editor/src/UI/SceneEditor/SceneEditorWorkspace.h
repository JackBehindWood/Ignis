#pragma once

#include "../Workspace/IWorkspace.h"
#include "../Panels/PanelRegistry.h"
#include "Workspace/SceneEditorContext.h"
#include <Ignis/Rendering/RenderGraph/RGBuilder.h>

namespace Ignis
{

class SceneEditorWorkspace : public WorkspaceBase
{
public:
    SceneEditorWorkspace(Scene& scene, SceneExtractor& extractor, SceneRenderer& sr, SceneView& view,
                         EditorSceneOverlay& overlay, PanelRegistry& registry, CommandDispatcher& dispatcher);
    ~SceneEditorWorkspace();

    const WorkspaceDefinition& definition() const override
    {
        return m_def;
    }
    IWorkspaceData* data() override
    {
        return &m_data;
    }
    void draw_menu_bar() override;
    void draw_compile_screen();

    bool has_pending_resize() const override;
    void flush_resize() override;

private:
    static WorkspaceDefinition make_definition(PanelRegistry& registry);

    const PanelRegistry* m_registry = nullptr;
    WorkspaceDefinition  m_def;
    RGBuilder            m_builder;
    SceneEditorData      m_data;
    Entity               m_selected_entity;
    SimulationState      m_sim_state = SimulationState::Stopped;
    GizmoMode            m_gizmo     = GizmoMode::Translate;
    InputContext         m_viewport_ctx;
};

} // namespace Ignis

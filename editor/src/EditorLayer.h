#pragma once

#include <Ignis.h>
#include <Ignis/Rendering/RenderGraph/RGBuilder.h>
#include "Viewport/EditorView.h"

#ifdef ENGINE_IMGUI
#include "UI/Panels/PanelRegistry.h"
#include "Commands/CommandDispatcher.h"
#include "UI/Workspace/WorkspaceManager.h"
#endif

namespace Ignis
{
class EditorLayer : public Layer
{
private:
    Scene              m_active_scene;
    EditorView         m_viewport;
    SceneRenderer      m_scene_renderer;
    EditorSceneOverlay m_overlay;
    RGBuilder          m_builder;
    bool               m_scene_ready = false;
    // A copy of the edit scene, alive from Play to Stop.
    UniquePtr<Scene> m_play_scene;

#ifdef ENGINE_IMGUI
    PanelRegistry     m_panel_registry;
    CommandDispatcher m_dispatcher;
    WorkspaceManager  m_workspace_manager{m_panel_registry, m_dispatcher};
    InputContext      m_global_editor_ctx{"EditorGlobal", 100};
#endif

public:
    EditorLayer();
    virtual ~EditorLayer() = default;

    virtual void attach() override;
    virtual void detach() override;
    virtual void update(Timestep ts) override;
    virtual void render() override;
    virtual void event(Event& event) override;

    bool window_resized(WindowResizeEvent& e);

#ifdef ENGINE_IMGUI
private:
    void sync_play_mode(struct SceneEditorData& data);
#endif
};
} // namespace Ignis

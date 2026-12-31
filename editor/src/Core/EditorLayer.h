#pragma once

#include <Ignis.h>
#include <Ignis/Rendering/RenderGraph/RGBuilder.h>
#include "Editing/EditorView.h"
#include <Ignis/Scene/SceneCapture.h>
#include <Ignis/Scene/VolumeBaker.h>
#include "Editing/PlaySession.h"
#include "Editing/SceneEditorContext.h"

#ifdef ENGINE_IMGUI
#include "UI/Workspace/PanelRegistry.h"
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
    SceneCapture       m_probe_capture;
    VolumeBaker        m_volume_baker;
    uint64_t           m_baked_revision = ~0ull; // of the last edit the probes have seen
    EditorSceneOverlay m_overlay;
    RGBuilder          m_builder;
    PlaySession        m_play{m_active_scene};
    CommandDispatcher  m_dispatcher;
    PanelStates        m_panels;
    ActionRegistry     m_actions;
    ShortcutRouter     m_shortcuts{m_actions};
    MenuRegistry       m_menus;
    AssetKindRegistry  m_kinds;
    SceneEditorContext m_context{&m_active_scene, m_viewport,  m_dispatcher, m_panels,
                                 m_actions,       m_shortcuts, m_menus,      m_kinds};
    bool               m_scene_ready = false;

#ifdef ENGINE_IMGUI
    PanelRegistry    m_panel_registry;
    WorkspaceManager m_workspace_manager{m_panel_registry, m_panels, m_shortcuts};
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

private:
    void save_screenshot();

private:
    void warn_stale_bakes(Scene& scene);
    void bake_probes();

#ifdef ENGINE_IMGUI
    void sync_play_mode();
#endif
};
} // namespace Ignis

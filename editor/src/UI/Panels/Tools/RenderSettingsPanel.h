#pragma once

#include "Editing/SceneEditorContext.h"
#include "UI/Workspace/IPanel.h"

namespace Ignis
{

// How the scene is rendered, under a heading for each part with its module's switch. The viewport's rendering button
// shows the same.
void draw_render_settings(SceneEditorContext& context);

class RenderSettingsPanel : public IPanel
{
public:
    static constexpr PanelInfo k_info{15, "Render Settings", PanelKind::Popup};

    explicit RenderSettingsPanel(SceneEditorContext& context)
        : m_context(context)
    {
    }

    void draw() override;
    // Opens as wide as its rows and tall enough for all of them.
    void push_window_style() override;

private:
    SceneEditorContext& m_context;
};

} // namespace Ignis

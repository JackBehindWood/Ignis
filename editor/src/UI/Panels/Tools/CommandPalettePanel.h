#pragma once

#include "UI/Workspace/IPanel.h"
#include "Editing/SceneEditorContext.h"

namespace Ignis
{

// Finds any action by name and runs it.
class CommandPalettePanel : public IPanel
{
public:
    static constexpr PanelInfo k_info{11, "Command Palette", PanelKind::Popup};

    explicit CommandPalettePanel(SceneEditorContext& context);
    ~CommandPalettePanel();

    void draw() override;

private:
    SceneEditorContext& m_context;
    char                m_query[128] = {};
};

} // namespace Ignis

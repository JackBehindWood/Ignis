#pragma once

#include "UI/Workspace/IPanel.h"
#include "Editing/SceneEditorContext.h"

namespace Ignis
{

// Lists every action and rebinds its shortcut.
class ShortcutsPanel : public IPanel
{
public:
    static constexpr PanelInfo k_info{10, "Shortcuts", PanelKind::Popup};

    explicit ShortcutsPanel(SceneEditorContext& context)
        : m_context(context)
    {
    }

    void draw() override;

private:
    void draw_row(const Action& action);

    SceneEditorContext& m_context;
    ActionID            m_capturing{};
};

} // namespace Ignis

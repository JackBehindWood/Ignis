#pragma once

#include "UI/Panels/IPanel.h"
#include "Workspace/SceneEditorContext.h"
#include "UI/ComponentInspector.h"

namespace Ignis
{

class PropertyPanel : public IPanel
{
private:
    SceneEditorContext& m_context;
    char                m_component_search[128] = "";
    ComponentInspector  m_inspector;
    void                draw_add_component_popup(SceneEditorContext* data, Entity* selected);

public:
    explicit PropertyPanel(SceneEditorContext& context);

    static constexpr PanelInfo k_info{4, "Properties", PanelKind::Docked};
    void                       draw() override;
};

} // namespace Ignis

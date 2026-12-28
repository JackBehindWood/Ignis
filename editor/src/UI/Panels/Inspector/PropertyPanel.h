#pragma once

#include "UI/Panels/IPanel.h"
#include "UI/ComponentInspector.h"

namespace Ignis
{

class SceneEditorData;

class PropertyPanel : public IPanel
{
private:
    char               m_component_search[128] = "";
    ComponentInspector m_inspector;
    void               draw_add_component_popup(SceneEditorData* data, Entity* selected);

public:
    PropertyPanel() = default;

    static constexpr PanelInfo k_info{4, "Properties", PanelKind::Docked};
    void                       draw(IWorkspaceData* ctx) override;
};

} // namespace Ignis

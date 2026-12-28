#pragma once

#include "UI/Panels/IPanel.h"

namespace Ignis
{

class SceneTreePanel : public IPanel
{
public:
    static constexpr PanelInfo k_info{1, "Scene Tree", PanelKind::Docked};

    SceneTreePanel() = default;

    void draw(IWorkspaceData* ctx) override;

private:
    void draw_entity_node(SceneEditorData* data, Entity& e);

    char m_search_buffer[256] = "";
};

} // namespace Ignis

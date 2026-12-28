#pragma once

#include "UI/Workspace/IPanel.h"
#include "Editing/SceneEditorContext.h"

namespace Ignis
{

class SceneTreePanel : public IPanel
{
public:
    static constexpr PanelInfo k_info{1, "Scene Tree", PanelKind::Docked};

    explicit SceneTreePanel(SceneEditorContext& context);
    ~SceneTreePanel();

    void draw() override;

private:
    SceneEditorContext& m_context;
    void                draw_entity_node(SceneEditorContext* data, Entity& e);

    char m_search_buffer[256] = "";
};

} // namespace Ignis

#pragma once

#include "UI/Workspace/IPanel.h"
#include "Editing/SceneEditorContext.h"

namespace Ignis
{

// Every .mat in the project, to pick the one to edit.
class MaterialListPanel : public IPanel
{
public:
    static constexpr PanelInfo k_info{13, "Materials", PanelKind::Docked};

    explicit MaterialListPanel(SceneEditorContext& context)
        : m_context(context)
    {
    }

    void update(float ts) override;
    void draw() override;

private:
    void scan();
    void create_material();
    void select(const Path& file);

    SceneEditorContext& m_context;
    Vector<Path>        m_files;
    float               m_since_scan = 1e9f; // the folder is read again now and then, for files made elsewhere
    String              m_search;
};

} // namespace Ignis

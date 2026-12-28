#pragma once

#include "UI/Workspace/IPanel.h"

namespace Ignis
{

class ProjectSettingsPanel : public IPanel
{
public:
    static constexpr PanelInfo k_info{12, "Project Settings", PanelKind::Popup};
    void                       draw() override;
};

} // namespace Ignis

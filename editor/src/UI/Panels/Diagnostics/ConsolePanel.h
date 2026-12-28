#pragma once

#include "UI/Panels/IPanel.h"
#include "Logging/ConsoleSink.h"

namespace Ignis
{

class ConsolePanel : public IPanel
{
public:
    static constexpr PanelInfo k_info{3, "Console", PanelKind::Docked};

    void draw(IWorkspaceData* ctx) override;

private:
    bool m_filter[6]      = {true, true, true, true, true, true};
    bool m_auto_scroll    = true;
    char m_input_buf[256] = {};
};

} // namespace Ignis

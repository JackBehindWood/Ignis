#pragma once

#include "UI/Workspace/IPanel.h"
#include "Core/ConsoleView.h"

namespace Ignis
{

class ConsolePanel : public IPanel
{
public:
    static constexpr PanelInfo k_info{3, "Console", PanelKind::Docked};

    void draw() override;

private:
    void refresh();
    void draw_toolbar();
    void draw_rows(float height);
    void draw_detail(float height);
    void draw_input();
    void copy_rows(bool selected_only) const;
    void open_source(const LogEntry& entry) const;

    Vector<LogEntry>           m_entries;
    Vector<ConsoleRow>         m_rows;
    ConsoleFilter              m_filter;
    ImGuiSelectionBasicStorage m_selection;
    uint64_t                   m_revision        = ~0ull;
    bool                       m_filter_changed  = true;
    bool                       m_auto_scroll     = true;
    char                       m_search_buf[128] = {};
    char                       m_input_buf[256]  = {};
};

} // namespace Ignis

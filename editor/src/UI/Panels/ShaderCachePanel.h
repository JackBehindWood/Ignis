#pragma once

#include "IPanel.h"
#include <Ignis/Rendering/Shaders/ShaderCache.h>

namespace Ignis
{

class ShaderCachePanel : public IPanel
{
public:
    PanelId     get_id() const override;
    const char* get_title() const override
    {
        return "Shader Cache";
    }
    void update(float ts, IWorkspaceData* ctx) override;
    void draw(IWorkspaceData* ctx) override;
    bool is_closeable() const override
    {
        return true;
    }
    bool is_popup() const override
    {
        return true;
    }

private:
    void refresh();
    void draw_toolbar();
    void draw_tree();
    void draw_source(size_t first, size_t last);
    void draw_details();
    bool is_visible(const ShaderRecord& record) const;

    Vector<ShaderRecord> m_records; // sorted by source, stage, defines
    Vector<Path>         m_queued;  // recompiled in update(), outside of the ImGui frame's draw
    String               m_selected;
    String               m_status;
    uint64_t             m_generation    = 0;
    float                m_since_refresh = 0.0f;
    bool                 m_clear_queued  = false;
    bool                 m_errors_only   = false;
    char                 m_filter[128]   = {};
};

} // namespace Ignis

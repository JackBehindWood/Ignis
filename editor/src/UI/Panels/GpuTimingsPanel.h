#pragma once

#include "IPanel.h"
#include <Ignis/Rendering/GRI/GRI.h>

namespace Ignis
{

class GpuTimingsPanel : public IPanel
{
public:
    PanelId     get_id() const override;
    const char* get_title() const override
    {
        return "GPU Timings";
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
    // Refreshed a few times a second, so the numbers can be read.
    Vector<GRIPassTiming> m_timings;
    float                 m_since_refresh = 1.0f;
};

} // namespace Ignis

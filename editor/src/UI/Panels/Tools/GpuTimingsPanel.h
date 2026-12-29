#pragma once

#include "UI/Workspace/IPanel.h"
#include <Ignis/Rendering/GRI/GRI.h>
#include "Editing/GpuTimingGroups.h"

namespace Ignis
{

class GpuTimingsPanel : public IPanel
{
public:
    static constexpr PanelInfo k_info{9, "GPU Timings", PanelKind::Popup};
    void                       update(float ts) override;
    void                       draw() override;

private:
    // Refreshed a few times a second, so the numbers can be read.
    Vector<GRIPassTiming> m_timings;
    float                 m_since_refresh = 1.0f;
    TimingHistory         m_gpu;
    TimingHistory         m_frame; // the time from one frame to the next
    bool                  m_frozen = false;
};

} // namespace Ignis

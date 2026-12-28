#pragma once

#include "UI/Panels/IPanel.h"
#include <Ignis/Rendering/GRI/GRI.h>

namespace Ignis
{

class GpuTimingsPanel : public IPanel
{
public:
    static constexpr PanelInfo k_info{9, "GPU Timings", PanelKind::Popup};
    void                       update(float ts, IWorkspaceData* ctx) override;
    void                       draw(IWorkspaceData* ctx) override;

private:
    // Refreshed a few times a second, so the numbers can be read.
    Vector<GRIPassTiming> m_timings;
    float                 m_since_refresh = 1.0f;
};

} // namespace Ignis

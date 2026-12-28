#include <Ignis.h>
#include "Workspace/PanelStates.h"

namespace Ignis
{

void PanelStates::reset(Span<const PanelId> defaults)
{
    m_states.clear();
    for (PanelId id : defaults)
    {
        m_states[id].open = true;
    }
}

void PanelStates::open(PanelId id)
{
    m_states[id].open = true;
    m_focus           = id;
}

void PanelStates::close(PanelId id)
{
    m_states[id] = {};
}

bool PanelStates::is_open(PanelId id) const
{
    const auto it = m_states.find(id);
    return it != m_states.end() && it->second.open;
}

void PanelStates::set_visible(PanelId id, bool visible)
{
    m_states[id].visible = visible;
}

bool PanelStates::is_visible(PanelId id) const
{
    const auto it = m_states.find(id);
    return it != m_states.end() && it->second.visible;
}

bool PanelStates::take_layout_reset()
{
    const bool wanted = m_layout_reset;
    m_layout_reset    = false;
    return wanted;
}

Optional<PanelId> PanelStates::take_focus()
{
    const Optional<PanelId> focus = m_focus;
    m_focus                       = NullOpt;
    return focus;
}

} // namespace Ignis

#pragma once

#include <Ignis/Foundation/Foundation.h>
#include "Workspace/PanelId.h"

namespace Ignis
{

// Which panels are open and seen. The UI reports visibility and carries out the requests.
class PanelStates
{
public:
    // Opens exactly these.
    void reset(Span<const PanelId> defaults);
    // Also asks for the panel to be brought to the front.
    void open(PanelId id);
    void close(PanelId id);
    bool is_open(PanelId id) const;

    // False for a closed panel and for one behind another tab.
    void set_visible(PanelId id, bool visible);
    bool is_visible(PanelId id) const;

    void request_layout_reset()
    {
        m_layout_reset = true;
    }
    bool              take_layout_reset();
    Optional<PanelId> take_focus();

private:
    struct State
    {
        bool open    = false;
        bool visible = false;
    };

    UnorderedMap<PanelId, State> m_states;
    Optional<PanelId>            m_focus;
    bool                         m_layout_reset = false;
};

} // namespace Ignis

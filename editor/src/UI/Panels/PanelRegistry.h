#pragma once

#include "IPanel.h"

namespace Ignis
{

struct PanelDescriptor
{
    PanelInfo info;
    UniquePtr<IPanel> (*factory)();
};

class PanelRegistry
{
public:
    template <typename T>
    void add()
    {
        register_panel({T::k_info, []() -> UniquePtr<IPanel> { return create_unique<T>(); }});
    }
    UniquePtr<IPanel>              create(PanelId id) const;
    const PanelDescriptor*         find(PanelId id) const;
    const Vector<PanelDescriptor>& all() const
    {
        return m_descs;
    }

private:
    void register_panel(PanelDescriptor desc);

    Vector<PanelDescriptor> m_descs;
};

} // namespace Ignis

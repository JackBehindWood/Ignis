#pragma once

#include "IPanel.h"

namespace Ignis
{

struct PanelDescriptor
{
    PanelInfo                     info;
    Function<UniquePtr<IPanel>()> factory;
};

class PanelRegistry
{
public:
    // The arguments are what the panel is constructed from; they must outlive the registry.
    template <typename T, typename... Args>
    void add(Args&... args)
    {
        register_panel({T::k_info, [&args...]() -> UniquePtr<IPanel> { return create_unique<T>(args...); }});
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

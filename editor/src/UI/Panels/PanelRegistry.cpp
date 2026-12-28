#include "edpch.h"
#include "PanelRegistry.h"

namespace Ignis
{

void PanelRegistry::register_panel(PanelDescriptor desc)
{
    IG_ASSERT(find(desc.info.id) == nullptr, "Panel ID already registered");
    m_descs.push_back(desc);
}

UniquePtr<IPanel> PanelRegistry::create(PanelId id) const
{
    const PanelDescriptor* desc = find(id);
    IG_ASSERT(desc, "PanelRegistry::create — unknown panel id");
    UniquePtr<IPanel> panel = desc->factory();
    panel->m_info           = desc->info;
    return panel;
}

const PanelDescriptor* PanelRegistry::find(PanelId id) const
{
    for (const PanelDescriptor& d : m_descs)
    {
        if (d.info.id == id)
        {
            return &d;
        }
    }
    return nullptr;
}

} // namespace Ignis

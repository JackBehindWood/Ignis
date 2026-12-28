#pragma once

#include "Assets/AssetKind.h"
#include <Ignis/Foundation/Foundation.h>

namespace Ignis
{

// The asset kinds the browser is limited to. Folders always show.
class AssetFilter
{
public:
    void toggle(AssetKind kind)
    {
        m_kinds ^= bit(kind);
    }
    bool contains(AssetKind kind) const
    {
        return (m_kinds & bit(kind)) != 0;
    }
    bool passes(AssetKind kind) const
    {
        return m_kinds == 0 || kind == AssetKind::Folder || contains(kind);
    }

private:
    static uint32_t bit(AssetKind kind)
    {
        return 1u << static_cast<uint32_t>(kind);
    }

    uint32_t m_kinds = 0;
};

// `path` itself when it is free, else with the first free " N" after its name.
Path unique_path(const Path& path);

} // namespace Ignis

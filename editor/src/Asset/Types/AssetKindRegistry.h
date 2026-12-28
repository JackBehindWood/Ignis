#pragma once

#include "Asset/Types/AssetKind.h"
#include <Ignis/Foundation/Foundation.h>

namespace Ignis
{

// What the editor does with a file of one kind. An empty function: nothing.
struct AssetKindHandlers
{
    Function<void(const Path&)> open; // double click and Enter
    Function<void(const Path&)> drop_on_viewport;
    const char*                 drop_hint = nullptr;
};

class AssetKindRegistry
{
public:
    AssetKindHandlers& of(AssetKind kind)
    {
        return m_handlers[static_cast<size_t>(kind)];
    }

private:
    AssetKindHandlers m_handlers[static_cast<size_t>(AssetKind::Count)];
};

} // namespace Ignis

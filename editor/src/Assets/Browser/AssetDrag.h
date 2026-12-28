#pragma once

#include <Ignis/Foundation/Foundation.h>
#include "Assets/Browser/AssetDragPayload.h"

namespace Ignis
{

AssetDragPayload build_drag_payload(const Path& root, const Vector<Path>& paths);

struct DragCounts
{
    int32_t mesh     = 0;
    int32_t texture  = 0;
    int32_t material = 0;
    int32_t other    = 0;
};

DragCounts count_drag_kinds(const AssetDragPayload& payload);

// The dragged files that would move: not those already in `destination`, nor a folder into itself.
Vector<Path> drop_sources(const AssetDragPayload& payload, const Path& root, const Path& destination);

// True when `path` is `folder` or lies below it, and when that cannot be told.
bool is_within(const Path& path, const Path& folder);

} // namespace Ignis

#include "edpch.h"
#include "Assets/Browser/AssetFilter.h"

namespace Ignis
{

Path unique_path(const Path& path)
{
    const bool   folder = Filesystem::is_directory(path);
    const String stem   = folder ? path.filename().string() : path.stem().string();
    const String ext    = folder ? String() : path.extension().string();
    Path         free   = path;
    for (int i = 1; Filesystem::exists(free); ++i)
    {
        free = path.parent_path() / (stem + " " + std::to_string(i) + ext);
    }
    return free;
}

} // namespace Ignis

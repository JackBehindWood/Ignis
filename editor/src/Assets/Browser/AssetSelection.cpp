#include "edpch.h"
#include "Assets/Browser/AssetSelection.h"

namespace Ignis
{

Optional<int32_t> nav_target(NavRequest nav, int32_t previous, int32_t count, int32_t columns, bool grid)
{
    int32_t step = 0;
    switch (nav)
    {
        case NavRequest::Down:
            step = grid ? columns : 1;
            break;
        case NavRequest::Up:
            step = grid ? -columns : -1;
            break;
        case NavRequest::Right:
            step = grid ? 1 : 0;
            break;
        case NavRequest::Left:
            step = grid ? -1 : 0;
            break;
        default:
            break;
    }
    if (step == 0 || count <= 0)
    {
        return NullOpt;
    }
    if (previous < 0 || previous >= count)
    {
        return 0;
    }
    return std::clamp(previous + step, 0, count - 1);
}

int32_t grid_columns(float width, float cell_width, float gap)
{
    return std::max(static_cast<int32_t>(width / (cell_width + gap)), 1);
}

Optional<int32_t> entry_index(const Vector<AssetDirectoryModel::Entry>& entries, const Path& path)
{
    const auto it = std::ranges::find(entries, path, &AssetDirectoryModel::Entry::path);
    if (it == entries.end())
    {
        return NullOpt;
    }
    return static_cast<int32_t>(it - entries.begin());
}

bool AssetSelection::contains(const Path& path) const
{
    return std::ranges::find(m_paths, path) != m_paths.end();
}

void AssetSelection::clear()
{
    m_paths.clear();
    m_anchor = -1;
}

void AssetSelection::set(const Path& path)
{
    m_paths = {path};
}

void AssetSelection::pick(const Path& path)
{
    set(path);
    m_anchor = -1;
}

void AssetSelection::select_single(int32_t index, const Entries& entries)
{
    set(entries[index].path);
    m_anchor = index;
}

void AssetSelection::toggle(const Path& path)
{
    if (const auto it = std::ranges::find(m_paths, path); it != m_paths.end())
    {
        m_paths.erase(it);
        return;
    }
    m_paths.push_back(path);
}

void AssetSelection::select_range(int32_t from, int32_t to, const Entries& entries)
{
    const int32_t last = std::min(std::max(from, to), static_cast<int32_t>(entries.size()) - 1);
    m_paths.clear();
    for (int32_t i = std::min(from, to); i <= last; ++i)
    {
        m_paths.push_back(entries[i].path);
    }
}

void AssetSelection::select_all(const Entries& entries)
{
    m_paths.clear();
    for (const auto& entry : entries)
    {
        m_paths.push_back(entry.path);
    }
}

void AssetSelection::set_range(int32_t from, int32_t to, bool selected, const Entries& entries)
{
    const int32_t last = std::min(std::max(from, to), static_cast<int32_t>(entries.size()) - 1);
    for (int32_t i = std::max(std::min(from, to), 0); i <= last; ++i)
    {
        if (contains(entries[i].path) != selected)
        {
            toggle(entries[i].path);
        }
    }
    if (selected)
    {
        m_anchor = to;
    }
}

void AssetSelection::prune(const Entries& entries)
{
    if (m_paths.empty())
    {
        return;
    }
    std::erase_if(m_paths, [&entries](const Path& selected)
                  { return std::ranges::none_of(entries, [&](const auto& e) { return e.path == selected; }); });
    if (m_paths.empty())
    {
        m_anchor = -1;
    }
}

} // namespace Ignis

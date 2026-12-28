#pragma once

#include "Assets/AssetDirectoryModel.h"

namespace Ignis
{

enum class NavRequest : uint8_t
{
    None,
    Left,
    Right,
    Up,
    Down,
    Activate
};

// The entry a movement lands on; none when it does not move in this view.
Optional<int32_t> nav_target(NavRequest nav, int32_t previous, int32_t count, int32_t columns, bool grid);

// How many tiles fit side by side; never less than one.
int32_t           grid_columns(float width, float cell_width, float gap);
Optional<int32_t> entry_index(const Vector<AssetDirectoryModel::Entry>& entries, const Path& path);

// What the asset browser has selected. The anchor is the entry a range starts from.
class AssetSelection
{
public:
    using Entries = Vector<AssetDirectoryModel::Entry>;

    const Vector<Path>& paths() const
    {
        return m_paths;
    }
    bool empty() const
    {
        return m_paths.empty();
    }
    int32_t anchor() const
    {
        return m_anchor;
    }
    bool contains(const Path& path) const;

    void clear();
    // Selects a path that was not clicked in the entry list; the anchor stays.
    void set(const Path& path);
    // As set, but there is no anchor any more.
    void pick(const Path& path);
    void select_single(int32_t index, const Entries& entries);
    void toggle(const Path& path);
    void select_range(int32_t from, int32_t to, const Entries& entries);
    void prune(const Entries& entries);
    void select_all(const Entries& entries);
    // Adds or removes a run of entries; `to` is the end that was clicked.
    void set_range(int32_t from, int32_t to, bool selected, const Entries& entries);

private:
    Vector<Path> m_paths;
    int32_t      m_anchor = -1;
};

} // namespace Ignis

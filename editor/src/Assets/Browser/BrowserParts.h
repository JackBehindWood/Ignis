#pragma once

#include <Ignis/Foundation/Foundation.h>

namespace Ignis
{

class RecentFiles
{
public:
    static constexpr size_t k_capacity = 10;

    void push(const Path& path);
    void remove(const Path& path);
    void clear();

    const Deque<Path>& paths() const
    {
        return m_paths;
    }

private:
    Deque<Path> m_paths;
};

// Follows a reload of all assets from the count still loading.
class ReloadProgress
{
public:
    void start();
    // True on the frame the reload finishes.
    bool tick(size_t active);

    bool running() const
    {
        return m_running;
    }
    float fraction(size_t active) const;

private:
    bool    m_running     = false;
    size_t  m_total       = 0;
    int32_t m_wait_frames = 0;
};

struct TreeItem
{
    Path path;
    bool is_dir;
};

// Folders first, each group by name.
Vector<TreeItem> list_directory(const Path& dir);

// True when `folder` is `current` or one of its parents below `root`.
bool is_on_path(const Path& folder, const Path& current, const Path& root);

// The folder above `current`; none at the asset root.
Optional<Path> parent_folder(const Path& current, const Path& root);

} // namespace Ignis

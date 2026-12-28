#include "edpch.h"
#include "Assets/Browser/BrowserParts.h"

namespace Ignis
{

void RecentFiles::push(const Path& path)
{
    std::erase(m_paths, path);
    m_paths.push_front(path);
    if (m_paths.size() > k_capacity)
    {
        m_paths.pop_back();
    }
}

void RecentFiles::remove(const Path& path)
{
    std::erase(m_paths, path);
}

void RecentFiles::clear()
{
    m_paths.clear();
}

void ReloadProgress::start()
{
    m_running     = true;
    m_total       = 0;
    m_wait_frames = 0;
}

bool ReloadProgress::tick(size_t active)
{
    if (!m_running)
    {
        return false;
    }
    if (m_total == 0 && active > 0)
    {
        m_total = active;
        return false;
    }
    // Loading may start a few frames after the request.
    if (active == 0 && (m_total > 0 || ++m_wait_frames >= 3))
    {
        m_running     = false;
        m_total       = 0;
        m_wait_frames = 0;
        return true;
    }
    return false;
}

float ReloadProgress::fraction(size_t active) const
{
    return m_total > 0 ? static_cast<float>(m_total - std::min(active, m_total)) / static_cast<float>(m_total) : 0.0f;
}

Vector<TreeItem> list_directory(const Path& dir)
{
    std::error_code  ec;
    Vector<TreeItem> items;
    for (const auto& entry : Filesystem::directory_iterator(dir, ec))
    {
        items.push_back({entry.path(), entry.is_directory()});
    }
    std::ranges::sort(items,
                      [](const TreeItem& a, const TreeItem& b)
                      {
                          if (a.is_dir != b.is_dir)
                          {
                              return a.is_dir;
                          }
                          return a.path.filename() < b.path.filename();
                      });
    return items;
}

bool is_on_path(const Path& folder, const Path& current, const Path& root)
{
    for (Path path = current; path != root && path != path.parent_path(); path = path.parent_path())
    {
        if (path == folder)
        {
            return true;
        }
    }
    return false;
}

Optional<Path> parent_folder(const Path& current, const Path& root)
{
    if (current.empty() || current == root)
    {
        return NullOpt;
    }
    return current.parent_path();
}

} // namespace Ignis

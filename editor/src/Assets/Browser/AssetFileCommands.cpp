#include "edpch.h"
#include "Assets/Browser/AssetFileCommands.h"
#include "Assets/Browser/AssetDrag.h"
#include "Assets/Browser/AssetFilter.h"

#include <chrono>

namespace Ignis
{

static String make_trash_name(const Path& p)
{
    auto   now  = std::chrono::steady_clock::now().time_since_epoch();
    auto   us   = std::chrono::duration_cast<std::chrono::microseconds>(now).count();
    String stem = p.stem().string();
    String ext  = p.extension().string();
    return stem + "_" + std::to_string(us) + ext;
}

// ---- RenameAssetCmd --------------------------------------------------------

void RenameAssetCmd::apply(const Path& src, const Path& dst)
{
    std::error_code ec;
    files->move(src, dst, ec);
    files->changed();
}

// ---- CreateFolderCmd -------------------------------------------------------

void CreateFolderCmd::execute()
{
    std::error_code ec;
    m_created = Filesystem::create_directory(folder_path, ec);
    files->changed();
}

void CreateFolderCmd::undo()
{
    if (!m_created)
    {
        return;
    }
    std::error_code ec;
    Filesystem::remove(folder_path, ec);
    files->changed();
}

// ---- MoveAssetCmd ----------------------------------------------------------

void MoveAssetCmd::apply(const Path& from, const Path& to)
{
    std::error_code ec;
    files->move(from, to, ec);
    files->changed();
}

// ---- PasteAssetsCmd --------------------------------------------------------

void PasteAssetsCmd::execute()
{
    std::error_code ec;
    m_placed.clear();
    for (const auto& src : src_paths)
    {
        Path dst = dest_dir / src.filename();
        if (!Filesystem::exists(src) || is_within(dst, src) || is_within(src, dst))
        {
            continue;
        }

        if (conflict == PasteConflict::KeepBoth)
        {
            dst = unique_path(dst);
        }

        Placed placed{src, dst, {}};
        if (Filesystem::exists(dst))
        {
            if (conflict != PasteConflict::Overwrite)
            {
                IG_WARN("'{}' already exists", dst.string());
                continue;
            }
            Filesystem::create_directories(files->trash_dir(), ec);
            placed.replaced = files->trash_dir() / make_trash_name(dst);
            if (!files->move(dst, placed.replaced, ec))
            {
                IG_ERROR("Could not replace '{}': {}", dst.string(), ec.message());
                continue;
            }
        }

        if (is_cut)
        {
            files->move(src, dst, ec);
        }
        else
        {
            Filesystem::copy(src, dst,
                             Filesystem::copy_options::recursive | Filesystem::copy_options::overwrite_existing, ec);
        }
        m_placed.push_back(std::move(placed));
    }
    files->changed();
}

void PasteAssetsCmd::undo()
{
    std::error_code ec;
    for (auto it = m_placed.rbegin(); it != m_placed.rend(); ++it)
    {
        if (is_cut)
        {
            files->move(it->dst, it->src, ec);
        }
        else
        {
            Filesystem::remove_all(it->dst, ec);
        }
        if (!it->replaced.empty())
        {
            files->move(it->replaced, it->dst, ec);
        }
    }
    files->changed();
}

// ---- DuplicateAssetsCmd ----------------------------------------------------

void DuplicateAssetsCmd::execute()
{
    std::error_code ec;
    m_copies.clear();
    for (const Path& source : sources)
    {
        if (!Filesystem::exists(source))
        {
            continue;
        }
        const Path copy = unique_path(source);
        Filesystem::copy(source, copy, Filesystem::copy_options::recursive, ec);
        m_copies.push_back(copy);
    }
    files->changed();
}

void DuplicateAssetsCmd::undo()
{
    std::error_code ec;
    for (const Path& copy : m_copies)
    {
        Filesystem::remove_all(copy, ec);
    }
    files->changed();
}

// ---- DeleteAssetsCmd -------------------------------------------------------

DeleteAssetsCmd::DeleteAssetsCmd(IAssetFiles& f, const Vector<Path>& paths, Path trash)
    : files(&f),
      trash_root(std::move(trash))
{
    records.reserve(paths.size());
    for (const auto& p : paths)
    {
        records.push_back({p, trash_root / make_trash_name(p)});
    }
}

void DeleteAssetsCmd::execute()
{
    std::error_code ec;
    Filesystem::create_directories(trash_root, ec);
    for (auto& rec : records)
    {
        if (Filesystem::exists(rec.original))
        {
            files->move(rec.original, rec.trashed, ec);
        }
    }
    files->changed();
}

void DeleteAssetsCmd::undo()
{
    std::error_code ec;
    for (auto& rec : records)
    {
        if (Filesystem::exists(rec.trashed))
        {
            files->move(rec.trashed, rec.original, ec);
        }
    }
    files->changed();
}

} // namespace Ignis

#pragma once

#include <Ignis/Foundation/Foundation.h>
#include "Assets/Browser/IAssetFiles.h"
#include "Commands/CommandDispatcher.h"

namespace Ignis
{

// ---- File operations -------------------------------------------------------

struct RenameAssetCmd : IReversibleCommand
{
    IAssetFiles* files;
    Path         old_path;
    Path         new_path;

    RenameAssetCmd(IAssetFiles& f, Path o, Path n)
        : files(&f),
          old_path(std::move(o)),
          new_path(std::move(n))
    {
    }

    void execute() override
    {
        apply(old_path, new_path);
    }
    void undo() override
    {
        apply(new_path, old_path);
    }

private:
    void apply(const Path& src, const Path& dst);
};

struct CreateFolderCmd : IReversibleCommand
{
    IAssetFiles* files;
    Path         folder_path;

    CreateFolderCmd(IAssetFiles& f, Path fp)
        : files(&f),
          folder_path(std::move(fp))
    {
    }

    void execute() override;
    void undo() override;

private:
    bool m_created = false;
};

struct MoveAssetCmd : IReversibleCommand
{
    IAssetFiles* files;
    Path         src;
    Path         dst;

    MoveAssetCmd(IAssetFiles& f, Path s, Path d)
        : files(&f),
          src(std::move(s)),
          dst(std::move(d))
    {
    }

    void execute() override
    {
        apply(src, dst);
    }
    void undo() override
    {
        apply(dst, src);
    }

private:
    void apply(const Path& from, const Path& to);
};

// ---- Paste -----------------------------------------------------------------

// What a paste does where the name is taken.
enum class PasteConflict : uint8_t
{
    Skip,
    Overwrite,
    KeepBoth
};

struct PasteAssetsCmd : IReversibleCommand
{
    IAssetFiles*  files;
    Vector<Path>  src_paths; // original source locations (NOT staging paths)
    Path          dest_dir;
    bool          is_cut;
    PasteConflict conflict;

    PasteAssetsCmd(IAssetFiles& f, Vector<Path> srcs, Path dest, bool cut, PasteConflict on_conflict)
        : files(&f),
          src_paths(std::move(srcs)),
          dest_dir(std::move(dest)),
          is_cut(cut),
          conflict(on_conflict)
    {
    }

    void execute() override;
    void undo() override;

private:
    struct Placed
    {
        Path src;
        Path dst;
        Path replaced; // empty: nothing was there
    };
    Vector<Placed> m_placed;
};

// ---- Duplicate -------------------------------------------------------------

struct DuplicateAssetsCmd : IReversibleCommand
{
    IAssetFiles* files;
    Vector<Path> sources;

    DuplicateAssetsCmd(IAssetFiles& f, Vector<Path> paths)
        : files(&f),
          sources(std::move(paths))
    {
    }

    void execute() override;
    void undo() override;

private:
    Vector<Path> m_copies;
};

// ---- Delete ----------------------------------------------------------------

// Moves files to .ignis_trash/<stem>_<timestamp><ext> so multiple deletes of
// identically-named files do not collide and undo() can locate each one.
struct DeleteAssetsCmd : IReversibleCommand
{
    IAssetFiles* files;
    Path         trash_root;

    struct TrashRecord
    {
        Path original;
        Path trashed; // trash_root / stem_timestamp.ext
    };
    Vector<TrashRecord> records;

    DeleteAssetsCmd(IAssetFiles& f, const Vector<Path>& paths, Path trash);

    void execute() override;
    void undo() override;
};

// ---- Tags ------------------------------------------------------------------

struct AddTagCmd : IReversibleCommand
{
    UnorderedMap<String, Vector<String>>* tags;
    String                                path_key;
    String                                tag;

    AddTagCmd(UnorderedMap<String, Vector<String>>* t, String k, String v)
        : tags(t),
          path_key(std::move(k)),
          tag(std::move(v))
    {
    }

    void execute() override
    {
        (*tags)[path_key].push_back(tag);
    }
    void undo() override
    {
        auto& v = (*tags)[path_key];
        v.erase(std::find(v.begin(), v.end(), tag));
    }
};

struct RemoveTagCmd : IReversibleCommand
{
    UnorderedMap<String, Vector<String>>* tags;
    String                                path_key;
    String                                tag;

    RemoveTagCmd(UnorderedMap<String, Vector<String>>* t, String k, String v)
        : tags(t),
          path_key(std::move(k)),
          tag(std::move(v))
    {
    }

    void execute() override
    {
        auto& v = (*tags)[path_key];
        v.erase(std::find(v.begin(), v.end(), tag));
    }
    void undo() override
    {
        (*tags)[path_key].push_back(tag);
    }
};

// ---- Favorites -------------------------------------------------------------

struct PinFavoriteCmd : IReversibleCommand
{
    Vector<Path>* favorites;
    Path          path;

    PinFavoriteCmd(Vector<Path>* f, Path p)
        : favorites(f),
          path(std::move(p))
    {
    }

    void execute() override
    {
        favorites->push_back(path);
    }
    void undo() override
    {
        favorites->erase(std::find(favorites->begin(), favorites->end(), path));
    }
};

struct UnpinFavoriteCmd : IReversibleCommand
{
    Vector<Path>* favorites;
    Path          path;

    UnpinFavoriteCmd(Vector<Path>* f, Path p)
        : favorites(f),
          path(std::move(p))
    {
    }

    void execute() override
    {
        favorites->erase(std::find(favorites->begin(), favorites->end(), path));
    }
    void undo() override
    {
        favorites->push_back(path);
    }
};

} // namespace Ignis

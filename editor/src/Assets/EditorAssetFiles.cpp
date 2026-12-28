#include "edpch.h"
#include "Assets/EditorAssetFiles.h"
#include "Assets/AssetDirectoryModel.h"
#include "Assets/EditorAssetManager.h"

namespace Ignis
{

bool EditorAssetFiles::move(const Path& from, const Path& to, std::error_code& ec)
{
    const bool moved = EditorAssetManager::get().move_file(from, to, ec);
    if (moved && on_moved)
    {
        on_moved(from, to);
    }
    return moved;
}

void EditorAssetFiles::changed()
{
    m_model.refresh();
}

Path EditorAssetFiles::trash_dir() const
{
    return m_model.assets_root().parent_path() / ".ignis_trash";
}

} // namespace Ignis

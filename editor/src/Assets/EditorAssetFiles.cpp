#include "edpch.h"
#include "Assets/EditorAssetFiles.h"
#include "Assets/AssetDirectoryModel.h"
#include "Assets/EditorAssetManager.h"

namespace Ignis
{

bool EditorAssetFiles::move(const Path& from, const Path& to, std::error_code& ec)
{
    return EditorAssetManager::get().move_file(from, to, ec);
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

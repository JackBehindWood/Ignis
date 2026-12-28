#include "edpch.h"
#include "Assets/EditorAssetManager.h"
#include "AssetClipboard.h"
#include "Assets/AssetDirectoryModel.h"
#include "AssetBrowserCommands.h"

namespace Ignis
{

void AssetClipboard::copy(const Vector<Path>& paths)
{
    m_clipboard = paths;
    m_is_cut    = false;
}

void AssetClipboard::cut(const Vector<Path>& paths)
{
    m_clipboard = paths;
    m_is_cut    = true;
    // No filesystem ops — the move happens at paste time so undo can restore to origin.
}

void AssetClipboard::paste_into(const Path& dest, CommandDispatcher* dispatcher, AssetDirectoryModel* model)
{
    if (m_clipboard.empty())
    {
        return;
    }

    bool conflict = false;
    for (const auto& src : m_clipboard)
    {
        if (Filesystem::exists(dest / src.filename()))
        {
            conflict = true;
            break;
        }
    }

    if (conflict)
    {
        m_pending_srcs   = m_clipboard;
        m_pending_dest   = dest;
        m_pending_is_cut = m_is_cut;
        m_open_confirm   = true;
    }
    else
    {
        execute_paste(m_clipboard, dest, m_is_cut, false, dispatcher, model);
    }
}

void AssetClipboard::overwrite_pending(CommandDispatcher* dispatcher, AssetDirectoryModel* model)
{
    execute_paste(m_pending_srcs, m_pending_dest, m_pending_is_cut, true, dispatcher, model);
    m_pending_srcs.clear();
}

void AssetClipboard::execute_paste(const Vector<Path>& srcs, const Path& dest, bool is_cut, bool overwrite,
                                   CommandDispatcher* dispatcher, AssetDirectoryModel* model)
{
    if (dispatcher)
    {
        dispatcher->commit(create_unique<PasteAssetsCmd>(model, srcs, dest, is_cut, overwrite));
    }
    else
    {
        std::error_code ec;
        for (const auto& src : srcs)
        {
            if (!Filesystem::exists(src))
            {
                continue;
            }
            Path dst = dest / src.filename();
            if (overwrite && Filesystem::exists(dst))
            {
                Filesystem::remove_all(dst, ec);
                ec.clear();
            }
            if (is_cut)
            {
                EditorAssetManager::get().move_file(src, dst, ec);
            }
            else
            {
                Filesystem::copy(
                    src, dst, Filesystem::copy_options::recursive | Filesystem::copy_options::overwrite_existing, ec);
            }
        }
        if (model)
        {
            model->refresh();
        }
    }

    if (is_cut)
    {
        clear();
    }
}

} // namespace Ignis

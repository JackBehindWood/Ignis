#include "edpch.h"
#include "AssetClipboard.h"
#include "AssetFileCommands.h"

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

void AssetClipboard::paste_into(const Path& dest, CommandDispatcher& dispatcher, IAssetFiles& files)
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
        execute_paste(m_clipboard, dest, m_is_cut, false, dispatcher, files);
    }
}

void AssetClipboard::overwrite_pending(CommandDispatcher& dispatcher, IAssetFiles& files)
{
    execute_paste(m_pending_srcs, m_pending_dest, m_pending_is_cut, true, dispatcher, files);
    m_pending_srcs.clear();
}

void AssetClipboard::execute_paste(const Vector<Path>& srcs, const Path& dest, bool is_cut, bool overwrite,
                                   CommandDispatcher& dispatcher, IAssetFiles& files)
{
    dispatcher.commit(create_unique<PasteAssetsCmd>(files, srcs, dest, is_cut, overwrite));

    if (is_cut)
    {
        clear();
    }
}

} // namespace Ignis

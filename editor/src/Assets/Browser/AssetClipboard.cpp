#include "edpch.h"
#include "AssetClipboard.h"
#include "AssetFileCommands.h"
#include "Assets/Browser/AssetDrag.h"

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
    if (!m_clipboard.empty())
    {
        request(m_clipboard, dest, m_is_cut, true, dispatcher, files);
    }
}

void AssetClipboard::transfer(const Vector<Path>& srcs, const Path& dest, bool move, CommandDispatcher& dispatcher,
                              IAssetFiles& files)
{
    request(srcs, dest, move, false, dispatcher, files);
}

void AssetClipboard::request(const Vector<Path>& srcs, const Path& dest, bool is_cut, bool from_clipboard,
                             CommandDispatcher& dispatcher, IAssetFiles& files)
{
    const bool conflict =
        std::ranges::any_of(srcs,
                            [&dest](const Path& src)
                            {
                                const Path dst = dest / src.filename();
                                return Filesystem::exists(dst) && !is_within(dst, src) && !is_within(src, dst);
                            });
    if (!conflict)
    {
        execute_paste(srcs, dest, is_cut, PasteConflict::Skip, from_clipboard, dispatcher, files);
        return;
    }
    m_pending_srcs           = srcs;
    m_pending_dest           = dest;
    m_pending_is_cut         = is_cut;
    m_pending_from_clipboard = from_clipboard;
    m_open_confirm           = true;
}

void AssetClipboard::overwrite_pending(CommandDispatcher& dispatcher, IAssetFiles& files)
{
    resolve_pending(PasteConflict::Overwrite, dispatcher, files);
}

void AssetClipboard::keep_both_pending(CommandDispatcher& dispatcher, IAssetFiles& files)
{
    resolve_pending(PasteConflict::KeepBoth, dispatcher, files);
}

void AssetClipboard::resolve_pending(PasteConflict on_conflict, CommandDispatcher& dispatcher, IAssetFiles& files)
{
    execute_paste(m_pending_srcs, m_pending_dest, m_pending_is_cut, on_conflict, m_pending_from_clipboard, dispatcher,
                  files);
    m_pending_srcs.clear();
}

void AssetClipboard::execute_paste(const Vector<Path>& srcs, const Path& dest, bool is_cut, PasteConflict on_conflict,
                                   bool from_clipboard, CommandDispatcher& dispatcher, IAssetFiles& files)
{
    dispatcher.commit(create_unique<PasteAssetsCmd>(files, srcs, dest, is_cut, on_conflict));

    if (is_cut && from_clipboard)
    {
        clear();
    }
}

} // namespace Ignis

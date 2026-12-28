#pragma once

#include <Ignis/Foundation/Foundation.h>

namespace Ignis
{

class CommandDispatcher;
class IAssetFiles;
enum class PasteConflict : uint8_t;

class AssetClipboard
{
public:
    void copy(const Vector<Path>& paths);
    void cut(const Vector<Path>& paths); // records intent; no filesystem op at cut time

    void paste_into(const Path& dest, CommandDispatcher& dispatcher, IAssetFiles& files);

    // Puts `srcs` into `dest`, asking first when something there would be replaced.
    void transfer(const Vector<Path>& srcs, const Path& dest, bool move, CommandDispatcher& dispatcher,
                  IAssetFiles& files);

    // A paste that would replace files waits for the UI to confirm it.
    bool take_confirm_request()
    {
        return std::exchange(m_open_confirm, false);
    }
    void overwrite_pending(CommandDispatcher& dispatcher, IAssetFiles& files);
    void keep_both_pending(CommandDispatcher& dispatcher, IAssetFiles& files);
    void cancel_pending()
    {
        m_pending_srcs.clear();
    }

    bool has_content() const
    {
        return !m_clipboard.empty();
    }
    bool is_cut() const
    {
        return m_is_cut;
    }
    const Vector<Path>& paths() const
    {
        return m_clipboard;
    }
    void clear()
    {
        m_clipboard.clear();
        m_is_cut = false;
    }

private:
    void request(const Vector<Path>& srcs, const Path& dest, bool is_cut, bool from_clipboard,
                 CommandDispatcher& dispatcher, IAssetFiles& files);
    void execute_paste(const Vector<Path>& srcs, const Path& dest, bool is_cut, PasteConflict on_conflict,
                       bool from_clipboard, CommandDispatcher& dispatcher, IAssetFiles& files);
    void resolve_pending(PasteConflict on_conflict, CommandDispatcher& dispatcher, IAssetFiles& files);

    Vector<Path> m_clipboard;
    bool         m_is_cut = false;

    Vector<Path> m_pending_srcs;
    Path         m_pending_dest;
    bool         m_pending_is_cut = false;
    // The waiting transfer came from the clipboard, which a cut then empties.
    bool m_pending_from_clipboard = false;
    bool m_open_confirm           = false;
};

} // namespace Ignis

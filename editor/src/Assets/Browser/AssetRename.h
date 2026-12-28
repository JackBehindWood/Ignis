#pragma once

#include <Ignis/Foundation/Foundation.h>

namespace Ignis
{

struct RenameOutcome
{
    enum class Kind : uint8_t
    {
        None,
        Rename,
        FinishScript
    };

    Kind   kind = Kind::None;
    Path   path;
    Path   target;
    String name;
};

// The name being typed in the browser: a rename, or a script that was just created.
class AssetRename
{
public:
    static constexpr size_t k_buffer_size = 256;

    void begin(const Path& path, const String& name);
    void begin_script(const Path& file);
    void cancel()
    {
        m_path.clear();
    }

    bool is_renaming(const Path& path) const
    {
        return path == m_path;
    }
    char* buffer()
    {
        return m_buffer;
    }
    // True once, on the first frame of a new script's text field.
    bool take_focus()
    {
        return std::exchange(m_focus, false);
    }

    RenameOutcome commit();
    // Names a new script that the browser is no longer showing.
    RenameOutcome leave_folder(const Path& current_dir);

private:
    Path m_path;
    Path m_new_script;
    bool m_focus                 = false;
    char m_buffer[k_buffer_size] = {};
};

} // namespace Ignis

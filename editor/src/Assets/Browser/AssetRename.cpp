#include "edpch.h"
#include "Assets/Browser/AssetRename.h"

namespace Ignis
{

void AssetRename::begin(const Path& path, const String& name)
{
    m_path = path;
    std::snprintf(m_buffer, sizeof(m_buffer), "%s", name.c_str());
}

void AssetRename::begin_script(const Path& file)
{
    begin(file, file.stem().string());
    m_new_script = file;
    m_focus      = true;
}

RenameOutcome AssetRename::commit()
{
    using Kind = RenameOutcome::Kind;
    RenameOutcome outcome;
    // A new script is named, not moved: its class takes the name too.
    if (!m_new_script.empty() && m_path == m_new_script)
    {
        const Path name = m_buffer;
        outcome         = {
            Kind::FinishScript, m_new_script, {}, name.extension() == ".h" ? name.stem().string() : name.string()};
        m_new_script.clear();
    }
    else if (!m_path.empty() && m_buffer[0] != '\0')
    {
        const Path      target = m_path.parent_path() / m_buffer;
        std::error_code ec;
        // A change of letter case finds the file itself on a case-insensitive disk.
        if (target != m_path && Filesystem::exists(target, ec) && !Filesystem::equivalent(m_path, target, ec))
        {
            IG_WARN("Cannot rename to '{}': it already exists", target.filename().string());
        }
        else if (target != m_path)
        {
            outcome = {Kind::Rename, m_path, target, {}};
        }
    }
    m_path.clear();
    return outcome;
}

RenameOutcome AssetRename::leave_folder(const Path& current_dir)
{
    if (m_new_script.empty() || m_new_script.parent_path() == current_dir)
    {
        return {};
    }
    m_path = m_new_script;
    return commit();
}

} // namespace Ignis

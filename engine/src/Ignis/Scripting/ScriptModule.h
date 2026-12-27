#pragma once

#include "Ignis/Core/DynamicLibrary.h"

namespace Ignis
{

// The project's script library. Load and unload only while no script instance exists.
class ScriptModule
{
public:
    explicit ScriptModule(Path library);
    ~ScriptModule();

    ScriptModule(const ScriptModule&)            = delete;
    ScriptModule& operator=(const ScriptModule&) = delete;

    // Loads a private copy and swaps the project's types. On failure the previous module stays.
    bool load();
    void unload();

    // True when the built library differs from the one last tried.
    bool has_new_build() const;

    bool is_loaded() const
    {
        return static_cast<bool>(m_module);
    }
    const String& error() const
    {
        return m_error;
    }
    const Path& library_path() const
    {
        return m_library;
    }

private:
    bool fail(String reason);

    Path                       m_library;
    Path                       m_copy;
    UniquePtr<DynamicLibrary>  m_module;
    Filesystem::file_time_type m_tried{};
    String                     m_error;
};

} // namespace Ignis

#pragma once

#include "Project/IProjectObserver.h"
#include <Ignis/Scripting/ScriptModule.h>

namespace Ignis
{

enum class PlayGate : uint8_t
{
    Ready,
    Building,
    Failed,
};

// Builds, loads and reloads the open project's script library.
class ScriptManager : public IProjectObserver
{
public:
    // Never destroyed: unloading during static destruction would outlive the type registry.
    static ScriptManager& get();

    void on_project_opened(const ProjectContext& ctx) override;
    void on_project_closed() override;

    // Call each frame. A new build is only swapped in while no script is running.
    void update(bool stopped, float ts);
    void build();
    // Compiles from scratch, changed or not. All scripts share one library, so this is all of them.
    void rebuild();
    // Whether Play may start: builds first if a script changed since the last build.
    PlayGate prepare_play();
    // The file a script class is named after; empty if there is none.
    Path find_script(const String& name) const;
    // Writes a script under a free default name; nothing builds until finish_script names it.
    Path create_script(const Path& directory, bool split);
    void finish_script(const Path& file, const String& name);

    bool is_building() const
    {
        return m_build.valid();
    }
    const String& status() const
    {
        return m_status;
    }

private:
    struct BuildResult
    {
        int    code;
        String output;
    };

    void finish_build(const BuildResult& result);
    // The script files of the project, sorted.
    Vector<Path> find_sources() const;

    Path                    m_project_root;
    UniquePtr<ScriptModule> m_module;
    Future<BuildResult>     m_build;
    // What the last build saw; a file added, removed or moved since then starts another.
    Vector<Path> m_sources;
    float        m_scan_timer = 0.0f;
    bool         m_naming     = false;
    bool         m_failed     = false;
    // Newest write time among the sources the last build saw.
    Filesystem::file_time_type m_built_time{};
    Filesystem::file_time_type newest_source_time() const;
    void                       load();
    bool                       is_class_name_free(const String& name) const;
    // Scripts may have changed while the project was closed.
    bool   m_build_on_open = false;
    String m_status;
};

} // namespace Ignis

#include "edpch.h"
#include "Project/ScriptManager.h"

#include "Project/ProjectManager.h"

#include <Ignis/Core/Shell.h>
#include <Ignis/Reflection/TypeRegistry.h>
#include <Ignis/Scripting/ModuleAbi.h>

namespace Ignis
{

namespace
{

bool is_identifier(const String& name)
{
    const auto letter = [](char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; };
    return !name.empty() && letter(name.front()) &&
           std::ranges::all_of(name, [&](char c) { return letter(c) || std::isdigit(static_cast<unsigned char>(c)); });
}

constexpr const char* k_methods[] = {"void create()", "void update(float ts)", "void destroy()"};

// With `split` the class only declares its methods; source_template defines them.
String script_template(const String& name, bool split)
{
    String methods;
    for (const char* method : k_methods)
    {
        methods += (methods.empty() ? ""
                    : split         ? ""
                                    : "\n") +
                   String("    ") + method + " override" + (split ? ";\n" : "\n    {\n    }\n");
    }
    return "#pragma once\n\n"
           "#include <Ignis/Scene/Components/Components.h>\n"
           "#include <Ignis/Scene/ScriptableEntity.h>\n\n"
           "namespace Game\n{\n\n"
           "IG_CLASS(Script)\n"
           "class " +
           name +
           " : public Ignis::ScriptableEntity\n{\n"
           "public:\n"
           "    IG_PROPERTY(Edit, Save)\n"
           "    float speed = 1.0f;\n\n" +
           methods +
           "};\n\n"
           "} // namespace Game\n";
}

String source_template(const String& name)
{
    String text = "#include \"" + name + ".h\"\n\nnamespace Game\n{\n";
    for (const char* method : k_methods)
    {
        const String signature = method;
        const size_t after     = signature.find(' ') + 1;
        text += "\n" + signature.substr(0, after) + name + "::" + signature.substr(after) + "\n{\n}\n";
    }
    return text + "\n} // namespace Game\n";
}

// Writes the header, and the source beside it when the script is split.
bool write_script(const Path& header, bool split)
{
    const String name = header.stem().string();
    const String text = script_template(name, split);
    BinaryWriter(header).write_bytes(text.data(), text.size());
    if (split)
    {
        const String source = source_template(name);
        BinaryWriter(Path(header).replace_extension(".cpp")).write_bytes(source.data(), source.size());
    }
    std::error_code code;
    return Filesystem::exists(header, code);
}

} // namespace

ScriptManager& ScriptManager::get()
{
    static ScriptManager* s_instance = new ScriptManager;
    return *s_instance;
}

void ScriptManager::on_project_opened(const ProjectContext& ctx)
{
    m_module.reset();
    m_naming       = false;
    m_project_root = ctx.in_memory ? Path{} : ctx.descriptor.root;
    m_status.clear();
    m_sources = find_sources();
    if (m_project_root.empty())
    {
        return;
    }
    const String stem = "Scripts_" + m_project_root.filename().string();
    m_module =
        create_unique<ScriptModule>(m_project_root / "build" / "bin" / IG_OUTPUT_DIR / DynamicLibrary::file_name(stem));
    std::error_code ec;
    m_build_on_open = !m_sources.empty() || Filesystem::exists(m_module->library_path(), ec);
}

void ScriptManager::on_project_closed()
{
    // The library stays loaded: a play scene may still hold instances. Opening a project replaces it.
}

Vector<Path> ScriptManager::find_sources() const
{
    Vector<Path>    sources;
    std::error_code ec;
    for (auto it = Filesystem::recursive_directory_iterator(m_project_root, ec);
         !ec && it != Filesystem::recursive_directory_iterator(); it.increment(ec))
    {
        const Path name = it->path().filename();
        // Kept in step with tools/forge_plugin/iht.py and tools/premake/scripts.lua.
        if (it.depth() == 0 && (name == "build" || name == "cache" || name == ".ignis_trash"))
        {
            it.disable_recursion_pending();
        }
        else if (name.extension() == ".h" || name.extension() == ".cpp")
        {
            sources.push_back(it->path());
        }
    }
    std::ranges::sort(sources);
    return sources;
}

void ScriptManager::update(bool stopped, float ts)
{
    if (is_ready(m_build))
    {
        finish_build(m_build.get());
    }
    if (is_building() || !m_module)
    {
        return;
    }
    if (m_build_on_open)
    {
        m_build_on_open = false;
        build();
        return;
    }
    m_scan_timer += ts;
    if (m_scan_timer >= 1.0f && !m_naming)
    {
        m_scan_timer = 0.0f;
        if (find_sources() != m_sources)
        {
            build();
            return;
        }
    }
    if (!stopped)
    {
        return;
    }
    std::error_code ec;
    if (m_module->is_loaded() && !Filesystem::exists(m_module->library_path(), ec))
    {
        m_module->unload();
        m_status = "Scripts unloaded";
        return;
    }
    if (m_module->has_new_build())
    {
        load();
    }
}

void ScriptManager::load()
{
    m_failed = !m_module->load();
    if (!m_failed)
    {
        m_status = "Scripts loaded";
        IG_INFO("Scripts loaded from {}", m_module->library_path().string());
    }
    else
    {
        m_status = "Script reload failed: " + m_module->error();
    }
}

Filesystem::file_time_type ScriptManager::newest_source_time() const
{
    Filesystem::file_time_type newest{};
    std::error_code            ec;
    for (const Path& source : find_sources())
    {
        newest = std::max(newest, Filesystem::last_write_time(source, ec));
    }
    return newest;
}

PlayGate ScriptManager::prepare_play()
{
    if (!m_module)
    {
        return PlayGate::Ready;
    }
    if (!is_building() && (find_sources() != m_sources || newest_source_time() != m_built_time))
    {
        build();
    }
    if (is_building())
    {
        return PlayGate::Building;
    }
    if (m_module->has_new_build())
    {
        load();
    }
    return m_failed ? PlayGate::Failed : PlayGate::Ready;
}

Path ScriptManager::find_script(const String& name) const
{
    for (const Path& source : m_sources)
    {
        if (source.stem() == name && source.extension() == ".h")
        {
            return source;
        }
    }
    return {};
}

void ScriptManager::build()
{
    if (is_building() || !m_module)
    {
        return;
    }
    String profile = IG_BUILD_CONFIG;
    std::ranges::transform(profile, profile.begin(), [](unsigned char c) { return std::tolower(c); });
    // Configure every time: a first script or a new .cpp changes the targets. Then make only the script library:
    // `forge compile` builds the whole workspace, this editor included.
    const String target = "Scripts_" + m_project_root.filename().string();
    // As many jobs as `forge compile` would use here.
    const String jobs    = "cd \"" + String(IG_REPO_DIR) +
                           "\" && j=$(forge config get --local build.jobs 2>/dev/null || forge config get build.jobs "
                           "2>/dev/null); [ \"${j:-0}\" -gt 0 ] 2>/dev/null || j=8; ";
    const String command = jobs + "cd \"" + String(IG_REPO_DIR) + "\" && forge -p " + profile +
                           " configure && make -C build -j$j config=" + profile + " " + target;

    m_naming     = false;
    m_sources    = find_sources();
    m_built_time = newest_source_time();
    m_failed     = false;
    m_status     = "Building scripts...";
    m_build      = run_async(
        [command]
        {
            BuildResult result;
            result.code = Shell::exec(command, &result.output);
            return result;
        });
}

void ScriptManager::rebuild()
{
    if (is_building() || !m_module)
    {
        return;
    }
    // Without its objects the project compiles again; the loaded library stays until the new one links.
    std::error_code ec;
    Filesystem::remove_all(m_project_root / "build" / "obj", ec);
    build();
}

void ScriptManager::finish_build(const BuildResult& result)
{
    if (result.code == 0)
    {
        m_status = "Build succeeded";
        return;
    }
    m_failed = true;
    m_status = "Build failed, see the console";
    Stringstream lines(result.output);
    String       line;
    bool         reported = false;
    while (std::getline(lines, line))
    {
        if (line.find("error") != String::npos)
        {
            IG_ERROR("{}", line);
            reported = true;
        }
    }
    if (!reported)
    {
        IG_ERROR("{}", result.output);
    }
}

bool ScriptManager::is_class_name_free(const String& name) const
{
    return !Reflect::TypeRegistry::find(name, Reflect::TypeKind::Script) &&
           std::ranges::none_of(find_sources(), [&](const Path& source) { return source.stem() == name; });
}

Path ScriptManager::create_script(const Path& directory, bool split)
{
    std::error_code code;
    const Path      projects = Path(IG_REPO_DIR) / "editor" / "projects";
    if (m_project_root.empty() || !Filesystem::equivalent(m_project_root.parent_path(), projects, code))
    {
        IG_ERROR("Scripts are only built for projects in editor/projects");
        return {};
    }

    String name = "NewScript";
    for (int number = 1; !is_class_name_free(name); ++number)
    {
        name = "NewScript" + std::to_string(number);
    }
    const Path file = directory / (name + ".h");
    if (!write_script(file, split))
    {
        IG_ERROR("Cannot write {}", file.string());
        return {};
    }
    m_naming = true;
    return file;
}

void ScriptManager::finish_script(const Path& file, const String& name)
{
    Path result = file;
    if (name != file.stem().string())
    {
        const Path      named = file.parent_path() / (name + ".h");
        std::error_code code;
        if (!is_identifier(name) || !is_class_name_free(name) || Filesystem::exists(named, code))
        {
            IG_ERROR("'{}' is taken or not a class name (letters, digits, underscores); kept {}", name,
                     file.filename().string());
        }
        else
        {
            // Nobody has edited it yet, so the template is simply written again under the new name.
            const Path source = Path(file).replace_extension(".cpp");
            const bool split  = Filesystem::exists(source, code);
            if (write_script(named, split))
            {
                Filesystem::remove(file, code);
                Filesystem::remove(source, code);
                result = named;
            }
        }
    }
    Shell::open_in_text_editor(result);
    build();
}

} // namespace Ignis

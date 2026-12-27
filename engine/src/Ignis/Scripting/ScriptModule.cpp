#include "igpch.h"
#include "Ignis/Scripting/ScriptModule.h"
#include "Ignis/Scripting/ModuleAbi.h"

namespace Ignis
{

namespace
{

void remove_file(const Path& path)
{
    std::error_code ignored;
    if (!path.empty())
    {
        Filesystem::remove(path, ignored);
    }
}

// Where the loaded copies go: beside the library, so a clean takes them too.
Path copy_directory(const Path& library)
{
    return library.parent_path() / "loaded";
}

} // namespace

ScriptModule::ScriptModule(Path library)
    : m_library(std::move(library))
{
    // Copies left by earlier runs.
    std::error_code ignored;
    Filesystem::remove_all(copy_directory(m_library), ignored);
}

ScriptModule::~ScriptModule()
{
    unload();
}

bool ScriptModule::has_new_build() const
{
    std::error_code error;
    const auto      written = Filesystem::last_write_time(m_library, error);
    return !error && written != m_tried;
}

bool ScriptModule::load()
{
    std::error_code error;
    const auto      written = Filesystem::last_write_time(m_library, error);
    if (error)
    {
        return fail("no script library at " + m_library.string());
    }
    m_tried = written;

    // A path that was loaded before would hand back the old image.
    const Path directory = copy_directory(m_library);
    Filesystem::create_directories(directory, error);
    const Path copy =
        directory / (m_library.stem().string() + "-" + std::to_string(static_cast<uint64_t>(UUID::create())) +
                     m_library.extension().string());
    if (!Filesystem::copy_file(m_library, copy, error))
    {
        return fail("cannot copy " + m_library.string() + ": " + error.message());
    }

    String                    reason;
    UniquePtr<DynamicLibrary> module = DynamicLibrary::load(copy, reason);
    const ScriptModuleInfo*   info   = nullptr;
    if (module)
    {
        if (void* entry = module->symbol(k_script_module_entry))
        {
            info = reinterpret_cast<ScriptModuleEntry>(entry)();
        }
        else
        {
            reason = "not a script module";
        }
    }
    if (info && StringView(info->abi) != k_module_abi)
    {
        reason = "built against a different engine or configuration; restart the editor";
        info   = nullptr;
    }
    if (!info)
    {
        module.reset();
        remove_file(copy);
        return fail(std::move(reason));
    }

    unload();
    info->register_types(Reflect::ModuleId::Project);
    m_module = std::move(module);
    m_copy   = copy;
    m_error.clear();
    return true;
}

void ScriptModule::unload()
{
    if (!m_module)
    {
        return;
    }
    Reflect::TypeRegistry::remove_module(Reflect::ModuleId::Project);
    m_module.reset();
    remove_file(m_copy);
    m_copy.clear();
}

bool ScriptModule::fail(String reason)
{
    m_error = std::move(reason);
    IG_CORE_ERROR("ScriptModule: {}", m_error);
    return false;
}

} // namespace Ignis

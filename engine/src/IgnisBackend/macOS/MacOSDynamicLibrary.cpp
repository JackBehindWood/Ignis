#include "igpch.h"
#include "Ignis/Core/DynamicLibrary.h"

#include <dlfcn.h>

namespace Ignis
{

namespace
{

class MacOSDynamicLibrary : public DynamicLibrary
{
public:
    explicit MacOSDynamicLibrary(void* handle)
        : m_handle(handle)
    {
    }

    ~MacOSDynamicLibrary() override
    {
        dlclose(m_handle);
    }

    void* symbol(const char* name) const override
    {
        return dlsym(m_handle, name);
    }

private:
    void* m_handle;
};

} // namespace

UniquePtr<DynamicLibrary> DynamicLibrary::load(const Path& path, String& error)
{
    void* handle = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle)
    {
        const char* reason = dlerror();
        error              = reason ? reason : "dlopen failed";
        return nullptr;
    }
    return UniquePtr<DynamicLibrary>(new MacOSDynamicLibrary(handle));
}

String DynamicLibrary::file_name(StringView stem)
{
    return "lib" + String(stem) + ".dylib";
}

} // namespace Ignis

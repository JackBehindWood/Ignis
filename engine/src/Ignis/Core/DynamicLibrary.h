#pragma once

#include "Ignis/Foundation/Filesystem.h"
#include "Ignis/Foundation/String.h"
#include "Ignis/Foundation/UniquePtr.h"

namespace Ignis
{

// Destroying it unloads the library. Nothing may keep a pointer into it past that.
class DynamicLibrary
{
public:
    virtual ~DynamicLibrary() = default;

    // Platform factories, implemented in IgnisBackend.
    static UniquePtr<DynamicLibrary> load(const Path& path, String& error);
    static String                    file_name(StringView stem);

    virtual void* symbol(const char* name) const = 0;
};

} // namespace Ignis

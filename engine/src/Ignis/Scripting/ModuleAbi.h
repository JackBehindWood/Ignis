#pragma once

#include "Ignis/Reflection/EngineAbi.gen.h"
#include "Ignis/Reflection/TypeRegistry.h"

#ifdef _WIN32
#define IG_MODULE_EXPORT __declspec(dllexport)
#else
#define IG_MODULE_EXPORT __attribute__((visibility("default")))
#endif

#if defined(IG_DEBUG)
#define IG_BUILD_CONFIG "Debug"
#elif defined(IG_RELEASE)
#define IG_BUILD_CONFIG "Release"
#else
#define IG_BUILD_CONFIG "Dist"
#endif

namespace Ignis
{

// Host and module must agree on this: engine headers decide every layout the two share.
inline constexpr const char* k_module_abi = IG_ENGINE_ABI "-" IG_BUILD_CONFIG;

struct ScriptModuleInfo
{
    const char* abi;
    void (*register_types)(Reflect::ModuleId module);
};

using ScriptModuleEntry = const ScriptModuleInfo* (*)();

inline constexpr const char* k_script_module_entry = "ignis_script_module";

} // namespace Ignis

#define IG_SCRIPT_MODULE(register_fn)                                                                                  \
    extern "C" IG_MODULE_EXPORT const ::Ignis::ScriptModuleInfo* ignis_script_module()                                 \
    {                                                                                                                  \
        static const ::Ignis::ScriptModuleInfo k_info = {::Ignis::k_module_abi, &register_fn};                         \
        return &k_info;                                                                                                \
    }

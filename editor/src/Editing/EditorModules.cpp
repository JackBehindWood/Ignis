#include "edpch.h"
#include "EditorModules.h"

#include "Ignis/Settings/EngineSettingsManager.h"
#include <Ignis/Reflection/Engine.gen.h>

namespace Ignis
{

namespace
{

template <typename... Components>
bool is_one_of(const Reflect::TypeInfo& type)
{
    return ((&type == &Reflect::TypeOf<Components>::get()) || ...);
}

// Sky stays unmarked: a photographed one is drawn without the module.
StringView module_of(const Reflect::TypeInfo& type)
{
    if (is_one_of<FogComponent>(type))
    {
        return AtmosphereModule::k_name;
    }
    if (is_one_of<AmbientOcclusionComponent, ScreenSpaceGIComponent, ScreenSpaceReflectionsComponent>(type))
    {
        return BounceModule::k_name;
    }
    if (is_one_of<ReflectionProbeComponent, IrradianceVolumeComponent>(type))
    {
        return LuxModule::k_name;
    }
    if (is_one_of<BloomComponent, ColourGradingComponent, VignetteComponent>(type))
    {
        return PostModule::k_name;
    }
    return {};
}

} // namespace

bool is_module_off(const EditorModule& module)
{
    const Vector<String>& names = EngineSettingsManager::get().settings().rendering.disabled_modules;
    return std::find(names.begin(), names.end(), module.name) != names.end();
}

void toggle_module(const EditorModule& module)
{
    EngineSettings  settings = EngineSettingsManager::get().settings();
    Vector<String>& names    = settings.rendering.disabled_modules;
    if (is_module_off(module))
    {
        std::erase(names, String(module.name));
    }
    else
    {
        names.emplace_back(module.name);
    }
    EngineSettingsManager::get().apply(settings);
}

const EditorModule* module_off_for(const Reflect::TypeInfo& type)
{
    const StringView name = module_of(type);
    for (const EditorModule& module : k_editor_modules)
    {
        if (module.name == name && is_module_off(module))
        {
            return &module;
        }
    }
    return nullptr;
}

} // namespace Ignis

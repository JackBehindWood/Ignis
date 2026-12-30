#pragma once

#include "Ignis/Rendering/Modules/Atmosphere/AtmosphereModule.h"
#include "Ignis/Rendering/Modules/Bounce/BounceModule.h"
#include "Ignis/Rendering/Modules/Lux/LuxModule.h"
#include "Ignis/Rendering/Modules/Post/PostModule.h"
#include "Ignis/Rendering/Modules/Resolve/ResolveModule.h"
#include "Ignis/Rendering/Modules/Shadow/ShadowModule.h"
#include "UI/ImExt/Icon.h"
#include <Ignis/Reflection/TypeInfo.h>

namespace Ignis
{

// What the editor says about a renderer module.
struct EditorModule
{
    StringView  name; // the module's own
    const char* action;
    const char* label;
    ImExt::Icon icon;
};

inline constexpr EditorModule k_editor_modules[] = {
    {ShadowModule::k_name, "View.Module.Shadow", "Soft shadows", ImExt::Icon::Shadow},
    {AtmosphereModule::k_name, "View.Module.Atmosphere", "Atmosphere and fog", ImExt::Icon::Sky},
    {BounceModule::k_name, "View.Module.Bounce", "Screen space light", ImExt::Icon::Bounce},
    {LuxModule::k_name, "View.Module.Lux", "Lux", ImExt::Icon::Bounce},
    {ResolveModule::k_name, "View.Module.Resolve", "Anti-aliasing", ImExt::Icon::Edges},
    {PostModule::k_name, "View.Module.Post", "Post processing", ImExt::Icon::Grading},
};

// Whether the engine settings turn it off.
bool is_module_off(const EditorModule& module);
void toggle_module(const EditorModule& module);
// The module that reads a component's settings, if it is off; null otherwise.
const EditorModule* module_off_for(const Reflect::TypeInfo& type);

} // namespace Ignis

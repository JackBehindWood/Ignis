#pragma once

#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Modules/ModuleRegistry.h"
#include "Ignis/Rendering/Modules/Atmosphere/AtmosphereModule.h"

namespace IgnisTests
{

// The view's atmosphere tables and sky light, which the sky module holds.
inline const Ignis::AtmosphereState& atmosphere_of(Ignis::SceneView& view)
{
    const Ignis::ModuleRegistry& modules = Ignis::Renderer::get_modules();
    return static_cast<Ignis::AtmosphereModule&>(modules.get(modules.find<Ignis::AtmosphereModule>())).atmosphere(view);
}

inline const Ignis::RGHistoryTexture& fog_history_of(Ignis::SceneView& view)
{
    auto& modules = Ignis::Renderer::get_modules();
    return static_cast<Ignis::AtmosphereModule&>(modules.get(modules.find<Ignis::AtmosphereModule>()))
        .fog_history(view);
}

} // namespace IgnisTests

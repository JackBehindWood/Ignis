#pragma once

#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Modules/Bounce/BounceModule.h"
#include "Ignis/Rendering/Modules/ModuleRegistry.h"

namespace IgnisTests
{

// The view's screen effect targets, which the bounce module holds.
inline Ignis::BounceViewState& bounce_of(Ignis::SceneView& view)
{
    const Ignis::ModuleRegistry& modules = Ignis::Renderer::get_modules();
    return static_cast<Ignis::BounceModule&>(modules.get(modules.find<Ignis::BounceModule>())).view_state(view);
}

} // namespace IgnisTests

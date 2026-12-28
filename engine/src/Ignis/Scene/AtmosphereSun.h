#pragma once

#include "Ignis/Scene/Scene.h"

namespace Ignis
{

// Whether the scene's sky is an atmosphere, which then follows a directional light.
bool has_atmosphere(const Scene& scene);

// The brightest ticked directional light, else the brightest of all; null when there is none.
entt::entity find_atmosphere_sun(const Scene& scene);

} // namespace Ignis

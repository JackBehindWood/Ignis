#pragma once

#include "Ignis/Rendering/Modules/Atmosphere/Atmosphere.h"
#include "Ignis/Rendering/Modules/Atmosphere/Fog.h"

#include <Ignis/Foundation/Optional.h>

namespace Ignis
{

// What a scene says about its air.
struct SkySettings
{
    Optional<AtmosphereParams> atmosphere;
    float                      aerial_scale = 1.0f; // of the air between camera and scene; zero for none
    Optional<FogSettings>      fog;
};

} // namespace Ignis

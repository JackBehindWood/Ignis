#include "igpch.h"
#include "DefaultModules.h"
#include "Ignis/Rendering/Modules/Bounce/BounceModule.h"
#include "Ignis/Rendering/Modules/ModuleRegistry.h"
#include "Ignis/Rendering/Modules/Lux/LuxModule.h"
#include "Ignis/Rendering/Modules/Post/PostModule.h"
#include "Ignis/Rendering/Modules/Resolve/ResolveModule.h"
#include "Ignis/Rendering/Modules/Shadow/ShadowModule.h"
#include "Ignis/Rendering/Modules/Atmosphere/AtmosphereModule.h"

namespace Ignis
{

void register_default_modules(ModuleRegistry& registry)
{
    registry.add<BounceModule>();
    registry.add<LuxModule>();
    registry.add<ShadowModule>();
    registry.add<AtmosphereModule>();
    registry.add<ResolveModule>();
    registry.add<PostModule>();
}

} // namespace Ignis

#include "igpch.h"
#include "DefaultModules.h"
#include "Ignis/Rendering/Modules/Bounce/BounceModule.h"
#include "Ignis/Rendering/Modules/ModuleRegistry.h"
#include "Ignis/Rendering/Modules/Post/PostModule.h"
#include "Ignis/Rendering/Modules/Resolve/ResolveModule.h"
#include "Ignis/Rendering/Modules/Shadow/ShadowModule.h"
#include "Ignis/Rendering/Modules/Sky/SkyModule.h"

namespace Ignis
{

void register_default_modules(ModuleRegistry& registry)
{
    registry.add<BounceModule>();
    registry.add<ShadowModule>();
    registry.add<SkyModule>();
    registry.add<ResolveModule>();
    registry.add<PostModule>();
}

} // namespace Ignis

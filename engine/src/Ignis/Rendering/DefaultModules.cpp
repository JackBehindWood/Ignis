#include "igpch.h"
#include "DefaultModules.h"
#include "Ignis/Rendering/Bounce/BounceModule.h"
#include "Ignis/Rendering/Modules/ModuleRegistry.h"
#include "Ignis/Rendering/Post/PostModule.h"
#include "Ignis/Rendering/Resolve/ResolveModule.h"
#include "Ignis/Rendering/Shadow/ShadowModule.h"
#include "Ignis/Rendering/Sky/SkyModule.h"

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

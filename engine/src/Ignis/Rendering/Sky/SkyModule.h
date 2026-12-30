#pragma once

#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Modules/Roles.h"

namespace Ignis
{

// The atmosphere, its sky, and the air and fog in front of everything.
class SkyModule final : public RenderModule
{
public:
    static constexpr StringView k_name = "sky";
    using Provides                     = TypeList<MediaRole>;
    using After                        = TypeList<ShadowRole>;
};

} // namespace Ignis

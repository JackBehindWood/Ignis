#pragma once

#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Modules/Roles.h"

namespace Ignis
{

// Soft shadows over the core's shadow maps.
class ShadowModule final : public RenderModule
{
public:
    static constexpr StringView k_name = "shadow";
    using Provides                     = TypeList<ShadowRole>;
};

} // namespace Ignis

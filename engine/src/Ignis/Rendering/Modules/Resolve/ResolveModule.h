#pragma once

#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Modules/Roles.h"

namespace Ignis
{

// Anti-aliasing: multisampling under forward+, and the temporal accumulation.
class ResolveModule final : public RenderModule
{
public:
    static constexpr StringView k_name = "resolve";
    using Provides                     = TypeList<ResolveRole>;

    void configure(ViewRequest& request) override;
    void record(RecordPoint point, RecordContext& context) override;
};

} // namespace Ignis

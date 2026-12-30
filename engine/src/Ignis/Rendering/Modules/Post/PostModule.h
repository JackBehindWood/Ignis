#pragma once

#include "Ignis/Rendering/Modules/Post/BloomPass.h"
#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Modules/Roles.h"

namespace Ignis
{

// What is done to the finished picture: metering, bloom, grading, lookup table, vignette and dither.
class PostModule final : public RenderModule
{
public:
    static constexpr StringView k_name = "post";
    using Provides                     = TypeList<PostRole>;

    void create_pipelines(PipelineContext& context) override;
    void prepare(PrepareContext& context) override;
    void develop(DevelopContext& context) override;

private:
    BloomMaterials m_bloom;
};

} // namespace Ignis

#pragma once

#include "Ignis/Rendering/Modules/Post/BloomPass.h"
#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Modules/Roles.h"

namespace Ignis
{

inline constexpr uint32_t k_bloom_debug_mode = 17;

// What is done to the finished picture: metering, bloom, grading, lookup table, vignette and dither.
class PostModule final : public RenderModule
{
public:
    static constexpr StringView k_name = "post";
    using Provides                     = TypeList<PostRole>;

    void                       create_pipelines(PipelineContext& context) override;
    std::span<const DebugView> debug_views() const override
    {
        static constexpr DebugView k_views[] = {{.mode = k_bloom_debug_mode, .develop_view = 1}};
        return k_views;
    }
    void prepare(PrepareContext& context) override;
    void develop(DevelopContext& context) override;

private:
    BloomMaterials m_bloom;
};

} // namespace Ignis

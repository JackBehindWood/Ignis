#pragma once

namespace Ignis
{
// Both light surfaces with the same clusters and shading function.
enum class ShadingPath : uint32_t
{
    ForwardPlus,
    Deferred,
};

struct RenderSettings
{
    bool        vsync        = true;
    uint32_t    msaa_samples = 4;
    uint32_t    target_fps   = 60;
    ShadingPath shading_path = ShadingPath::ForwardPlus;
};

struct EngineSettings
{
    RenderSettings rendering;
};

} // namespace Ignis

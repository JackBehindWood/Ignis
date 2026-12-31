#pragma once

#include <Ignis/Foundation/Foundation.h>

namespace Ignis
{
// Both light surfaces with the same clusters and shading function.
enum class ShadingPath : uint32_t
{
    ForwardPlus,
    Deferred,
};

// What the screen space effects cost; how they look is the scene's.
enum class ScreenQuality : uint8_t
{
    Low,
    High,
    Ultra,
};

// How sharp and smooth shadows are; where they fall is the scene's.
enum class ShadowQuality : uint8_t
{
    Low,
    High,
    Ultra,
};

// How finely fog is sampled; how it looks is the scene's.
enum class VolumetricQuality : uint8_t
{
    Low,
    High,
    Ultra,
};

struct RenderSettings
{
    bool              vsync              = true;
    uint32_t          msaa_samples       = 4;
    uint32_t          target_fps         = 60;
    ShadingPath       shading_path       = ShadingPath::ForwardPlus;
    bool              temporal_aa        = true; // the editor viewport; other views decide for themselves
    float             sharpness          = 0.5f; // of an accumulated frame, 0 to 1
    bool              smaa               = false;
    bool              virtual_shadows    = false; // the editor viewport's
    ScreenQuality     screen_quality     = ScreenQuality::High;
    ShadowQuality     shadow_quality     = ShadowQuality::High;
    VolumetricQuality volumetric_quality = VolumetricQuality::High;
    // Renderer modules by name. One that is not registered keeps its place in the file.
    Vector<String> disabled_modules;
};

struct EngineSettings
{
    RenderSettings rendering;
};

} // namespace Ignis

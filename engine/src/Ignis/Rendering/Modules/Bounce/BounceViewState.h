#pragma once

#include "Ignis/Rendering/GRI/GRIResource.h"
#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/RenderGraph/RGHistory.h"
#include "Ignis/Rendering/RenderGraph/RGResource.h"

namespace Ignis
{

// What the screen space effects found, for the lit passes; invalid when they did not run.
struct ScreenLightingHandles
{
    RGTextureHandle indirect; // bounced light, visibility
    RGTextureHandle bent;     // bent normal
    RGTextureHandle view_depth;
    RGTextureHandle specular; // reflected light by how sure it is, and how sure
    RGTextureHandle meta;     // what the denoiser keeps of a traced pixel, for its debug view
};

// What a denoised signal keeps between frames, at the resolution it was traced.
struct DenoiserHistory
{
    RGHistoryTexture signal;
    RGHistoryTexture fast;   // the last few frames' mean, which bounds the long one
    RGHistoryTexture bounce; // the bounced light, filtered beside the signal
    RGHistoryTexture fast_bounce;
    RGHistoryTexture meta;                // normal, view depth and frames gathered
    float            pre_exposure = 1.0f; // the one the light in them was stored at

    void invalidate()
    {
        signal.invalidate();
        fast.invalidate();
        bounce.invalidate();
        fast_bounce.invalidate();
        meta.invalidate();
    }
};

// What the module keeps of one view, at the view's size.
struct BounceViewState final : ModuleViewState
{
    DenoiserHistory ambient_history;
    DenoiserHistory reflection_history;
    GRITexture2DPtr screen_specular_rt;
    GRITexture2DPtr screen_indirect_rt;
    GRITexture2DPtr screen_bent_rt;
    GRITexture2DPtr screen_view_depth_rt;
    GRITexture2DPtr depth_pyramid_rt;  // closest depth of each area
    GRITexture2DPtr colour_pyramid_rt; // last frame's lit colour and its means
    uint32_t        width   = 0;
    uint32_t        height  = 0;
    uint32_t        samples = 0;
};

} // namespace Ignis

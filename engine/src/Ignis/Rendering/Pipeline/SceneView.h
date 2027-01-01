#pragma once

#include "Ignis/Rendering/Pipeline/ViewState.h"
#include "Ignis/Settings/EngineSettings.h"

namespace Ignis
{
class ShaderBinder;

// Debug views below this are of the scene; from here on a pass after it shows them, over a lit and accumulated frame,
// unless a module or the core says the scene's own passes do.
inline constexpr uint32_t k_first_pass_debug_mode = 15;
inline constexpr uint32_t k_luminance_debug_mode  = 18; // of the meter
inline constexpr uint32_t k_shadow_debug_mode     = 26; // shadow visibility

// Everything that differs per view or lives across its frames. A view is rendered at most once per frame.
class SceneView
{
public:
    void resize(uint32_t w, uint32_t h);

    // The developed display image.
    GRITexture2D* get_output() const
    {
        return m_state.ldr_rt.get();
    }
    // The next render starts its accumulation again: for camera cuts.
    void reset_history()
    {
        ++m_state.cuts;
    }
    // Binds the frame data of the last render without its jitter, for passes drawn over it.
    void bind_frame(ShaderBinder& binder) const;

    // For the code that renders the view.
    ViewState& state()
    {
        return m_state;
    }

    uint32_t debug_mode = 0;
    // Off shades every light for every surface: the same image, slower.
    bool clustered_lights = true;
    // Off leaves the far plane transparent black, for captures that keep the sky live.
    bool sky_behind = true;
    // Off leaves out the scene's screen space effects.
    bool              screen_effects     = true;
    ScreenQuality     screen_quality     = ScreenQuality::High;
    ShadowQuality     shadow_quality     = ShadowQuality::High;
    VolumetricQuality volumetric_quality = VolumetricQuality::High;
    // Shadow maps in pages drawn as the screen needs them, in place of the atlases. Needs a module that makes them.
    bool virtual_shadows = false;
    // Of its page pool; zero takes the shadow quality's.
    uint32_t virtual_shadow_pages = 0;
    // Pages redrawn a frame before the rest wait their turn; zero takes an eighth of the pool.
    uint32_t virtual_shadow_budget = 0;
    // Zero takes the quality setting's; tests ask for enough to converge.
    uint32_t screen_slices     = 0;
    uint32_t screen_steps      = 0;
    uint32_t screen_iterations = 0;    // of a reflection ray's search
    bool     screen_filter     = true; // over frames and space; off to measure the method alone
    bool     screen_reuse      = true; // of neighbours' reflection rays; off to measure a pixel's own
    // Jitters the camera and accumulates over frames. Off in the debug views.
    bool temporal_aa = false;
    bool smaa        = false;
    // Of the accumulated image, 0 to 1.
    float sharpness = 0.5f;
    // Noise of one code value against banding. Off by default, so renders compare exactly.
    bool dither = false;
    // Moves exposure between the light and the develop step; the image must not change.
    int32_t pre_exposure_shift = 0;
    // Exposure follows the image where the scene's settings ask for it. Off by default, so single renders, thumbnails
    // and previews expose the same every time.
    bool  auto_exposure = false;
    float delta_time    = 0.0f; // seconds since the last render, for how fast it follows
    // Holds an adapting view's exposure where it is.
    bool lock_exposure = false;
    // Off leaves out bloom, grading and the vignette; exposure and tonemapper stay.
    bool post_effects = true;

    // What the meter last saw, a few frames old; not valid unless the view adapts.
    const ExposureStats& exposure_stats() const
    {
        return m_state.exposure_stats;
    }
    const CullStats& cull_stats() const
    {
        return m_state.cull_stats;
    }
    // Shadow map tiles drawn and reused by the last frame.
    Pair<uint32_t, uint32_t> shadow_tiles() const
    {
        uint32_t cached = 0;
        for (const ShadowDraw& draw : m_state.shadow_draws)
        {
            cached += draw.cached;
        }
        return {static_cast<uint32_t>(m_state.shadow_draws.size()) - cached, cached};
    }
    // A debug view that draws its own colours in place of the image.
    bool replaces_image() const
    {
        return debug_mode != 0 && post_debug_mode() == 0;
    }
    // What the develop step shows of the post passes: a module's view, 2 for luminance, or 0.
    uint32_t post_debug_mode() const;
    // The debug view the scene's own passes draw.
    uint32_t scene_debug_mode() const;

private:
    ViewState m_state;
};
} // namespace Ignis

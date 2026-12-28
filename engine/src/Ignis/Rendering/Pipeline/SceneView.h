#pragma once

#include "Ignis/Rendering/Pipeline/ViewState.h"

namespace Ignis
{
class ShaderBinder;

// Debug views from here on show the accumulation itself, so they keep it running: motion, then rejection.
inline constexpr uint32_t k_first_temporal_debug_mode = 15;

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
        m_state.jitter_frame = 0;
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
    // Jitters the camera and accumulates over frames. Off in the debug views.
    bool temporal_aa = false;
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

    // The debug view the scene's own passes draw.
    uint32_t scene_debug_mode() const
    {
        return debug_mode >= k_first_temporal_debug_mode ? 0 : debug_mode;
    }

private:
    ViewState m_state;
};
} // namespace Ignis

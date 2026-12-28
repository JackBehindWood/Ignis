#pragma once

#include "Ignis/Rendering/Pipeline/ViewState.h"

namespace Ignis
{
class ShaderBinder;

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
    // Binds the frame data of the last render, for passes drawn over it.
    void bind_frame(ShaderBinder& binder) const;

    // For the code that renders the view.
    ViewState& state()
    {
        return m_state;
    }

    uint32_t debug_mode = 0;
    // Off shades every light for every surface: the same image, slower.
    bool clustered_lights = true;

private:
    ViewState m_state;
};
} // namespace Ignis

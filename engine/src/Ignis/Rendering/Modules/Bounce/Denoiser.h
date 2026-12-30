#pragma once

#include "Ignis/Rendering/Modules/Bounce/BounceViewState.h"
#include "Ignis/Rendering/Modules/Bounce/ScreenGrid.h"

namespace Ignis
{
struct BouncePipelines;
class RGBuilder;
struct RenderScene;

// Traced at half resolution: the open direction and visibility, and the light bounced onto the surface.
struct DenoisedSignals
{
    RGTextureHandle open;
    RGTextureHandle bounce;
    RGTextureHandle meta; // of a filtered result: normal, view depth and frames gathered
};

// What the signals are, which decides how history is found and how far they are blurred.
enum class DenoiseKind : uint32_t
{
    Ambient,
    Reflections, // the second signal is the ray's length
};

// Filters signals traced from the full pixel `offset` of each block, over frames and space. Gives them filtered at the
// same size, which is also next frame's history.
DenoisedSignals add_denoise_passes(SceneView& view, const RenderScene& rs, RGBuilder& builder,
                                   const BouncePipelines& owned, const DenoisedSignals& traced,
                                   const ScreenInputs& inputs, RGTextureHandle velocity, DenoiserHistory& history,
                                   const uint32_t (&offset)[2], DenoiseKind kind);

} // namespace Ignis

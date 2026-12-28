#pragma once

#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/Pipeline/FrameData.h"

namespace Ignis
{

inline constexpr uint32_t k_cascade_tile = 2048;
inline constexpr uint32_t k_local_tile   = 512;
inline constexpr uint32_t k_shadow_atlas = 4096;

// One rendering of the casters from a light into a tile of an atlas.
struct ShadowView
{
    Math::Mat4f view_projection;
    uint32_t    x = 0, y = 0, size = 0;
    bool        cascade = false; // drawn into the cascade atlas, with casters behind the near plane flattened onto it
};

// Turns the lights that want shadows (shadow_index 0) into views, and writes their indices and matrices into the
// frame data. Lights beyond the atlas lose their shadow.
Vector<ShadowView> build_shadow_views(const CameraData& camera, float shadow_distance, GPUFrameData& frame,
                                      Vector<GPULightData>& lights);

// Whether a bounding sphere can cast into the view.
bool casts_into(const ShadowView& view, const Math::Vec3f& centre, float radius);

} // namespace Ignis

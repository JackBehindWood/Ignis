#pragma once

#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/Pipeline/FrameData.h"
#include "Ignis/Rendering/Lighting/ShadowAtlas.h"
#include "Ignis/Math/Frustum.h"

namespace Ignis
{

inline constexpr uint32_t k_cascade_tile = 2048;
inline constexpr uint32_t k_local_tile   = 512;
inline constexpr uint32_t k_shadow_atlas = 4096;

// One rendering of the casters from a light into a tile of an atlas.
struct ShadowView
{
    Math::Mat4f   view_projection;
    uint32_t      x = 0, y = 0, size = 0;
    bool          cascade = false; // drawn into the cascade atlas, with casters behind the near plane flattened onto it
    Math::Frustum frustum{};
    Math::Vec3f   origin;              // of a local light
    float         range = 0.0f;        // of a local light
    Math::Vec3f   facing;              // of a one sided light: what lies wholly behind casts nothing
    float         fade         = 1.0f; // how much of its shadow shows
    uint64_t      key          = 0;    // of a local light's face, the same from frame to frame
    uint32_t      index        = 0;    // of its GPUShadowView
    float         near_z       = 0.0f;
    float         texel_at_one = 0.0f; // the width of its view at distance one
};

// Turns the lights that want shadows (shadow_index 0) into views, and writes their indices into the lights and
// their matrices into `data`: the cascades first. Local tiles grow with the light's size on a screen of
// `screen_height` pixels. With `paged`, no projection depends on a tile's size, so that pages stay good as the camera
// moves.
Vector<ShadowView> build_shadow_views(const CameraData& camera, float shadow_distance, GPUFrameData& frame,
                                      Vector<GPULightData>& lights, const Vector<ShadowSource>& sources,
                                      ShadowAtlas& atlas, uint32_t screen_height, float delta_time,
                                      Vector<GPUShadowView>& data, uint32_t cascade_tile = k_cascade_tile,
                                      bool paged = false);

// Whether a bounding sphere can cast into the view.
bool casts_into(const ShadowView& view, const Math::Vec3f& centre, float radius);

} // namespace Ignis

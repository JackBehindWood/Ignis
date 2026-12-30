#pragma once

#include "Ignis/Rendering/Sky/Fog.h"
#include "Ignis/Math/Math.h"
#include "Ignis/Rendering/Lighting/LightData.h"

#include <cstddef>
#include <cstdint>

namespace Ignis
{

struct GPUFrameData
{
    Math::Mat4f view_projection;
    Math::Vec3f camera_world_pos;
    float       pre_exposure           = 1.0f; // already applied to everything that emits light
    uint32_t    num_directional_lights = 0;
    uint32_t    num_punctual_lights    = 0;
    uint32_t    debug_mode             = 0;
    // Set by passes without a tonemap step, so the material shader writes display colours itself.
    uint32_t    encode_output   = 0;
    float       exposure        = 0.0f; // in EV
    uint32_t    sample_count    = 1;
    float       sky_rotation[2] = {1.0f, 0.0f}; // cosine and sine of the sky's yaw
    float       cascade_ends[4] = {};           // view depth where each cascade stops
    Math::Vec3f camera_forward;
    uint32_t    num_cascades = 0;
    Math::Vec4f cluster_depth_plane;            // dot with a world position gives its view depth
    float       cluster_params[4] = {};         // where slicing starts, its scale, enabled, orthographic
    Math::Mat4f cluster_view_projection;        // view_projection without jitter, which the light lists are built with
    float       mip_bias                = 0.0f; // for material textures
    Math::Vec3f sky_scale               = {1.0f, 1.0f, 1.0f}; // the sky's maps to scene radiance, pre-exposed
    float       screen_direct_occlusion = 0.0f;               // how much screen occlusion darkens direct light
    float       screen_gi               = 0.0f;               // bounced light is on
    uint32_t    shadow_frame            = 0;                  // moves the shadow filters' noise
    uint32_t    shadow_quality          = 0;                  // ShadowQuality
    float       aerial_inverse_range    = 0.0f;               // one over the metres the air volumes reach
    GPUFog      fog;
};
static_assert(offsetof(GPUFrameData, fog) % 16 == 0);       // a struct in FrameUniforms
static_assert(offsetof(GPUFrameData, cascade_ends) == 112); // a float4 in FrameUniforms
static_assert(offsetof(GPUFrameData, cluster_depth_plane) == 144);
static_assert(offsetof(GPUFrameData, cluster_view_projection) == 176);

} // namespace Ignis

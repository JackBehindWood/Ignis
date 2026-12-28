#pragma once

#include "Ignis/Math/Math.h"
#include "Ignis/Rendering/Lighting/LightData.h"

#include <cstdint>

namespace Ignis
{

struct GPUFrameData
{
    Math::Mat4f         view_projection;
    Math::Vec3f         camera_world_pos;
    float               _pad0 = 0.0f;
    GPUDirectionalLight directional_lights[k_max_directional_lights];
    GPUPointLight       point_lights[k_max_point_lights];
    uint32_t            num_directional_lights = 0;
    uint32_t            num_point_lights       = 0;
    uint32_t            debug_mode             = 0;
    // Set by passes without a tonemap step, so the material shader writes display colours itself.
    uint32_t      encode_output = 0;
    GPUSpotLight  spot_lights[k_max_spot_lights];
    uint32_t      num_spot_lights = 0;
    float         exposure        = 0.0f; // in EV
    uint32_t      sample_count    = 1;
    float         _pad1           = 0.0f;
    float         cascade_ends[4] = {}; // view depth where each cascade stops
    Math::Vec3f   camera_forward;
    uint32_t      num_cascades = 0;
    GPUShadowView shadow_views[k_shadow_cascades + k_max_local_shadows];
};

} // namespace Ignis
